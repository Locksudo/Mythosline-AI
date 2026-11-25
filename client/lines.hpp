// Lines out of a stream of bytes (BRIEF-S3-02): the engine's standard output, and the player's
// standard input when it is not a Windows console.
#pragma once
#include <cstddef>
#include <functional>
#include <string>

namespace client {

// Splits bytes into lines. A line ends at '\n', and a '\r' just before the '\n' is dropped; a line
// can be any length. A last line with no '\n' after it is still a line, as std::getline reads it.
class LineReader {
public:
    // Puts up to `size` bytes in `buffer` and returns how many: 0 at the end of the stream, after
    // which it is not called again.
    using Read = std::function<std::size_t(char* buffer, std::size_t size)>;

    explicit LineReader(Read read);

    // The next line, without its line end; false once the stream has ended and every line is taken.
    bool next(std::string& line);
    // Whether the line `next` last gave ended in a '\n', rather than at the end of the stream.
    bool last_had_end() const { return last_had_end_; }
    // Whether a whole line is already read and waiting, so that `next` gives it without reading.
    bool has_line() const;

private:
    Read read_;
    bool last_had_end_ = false;
    std::string buffer_;        // bytes read and not yet taken, from start_ on
    std::size_t start_ = 0;     // where the next line begins in buffer_
    std::size_t searched_ = 0;  // how many bytes from start_ on are known to hold no '\n'
    bool ended_ = false;
};

}  // namespace client
