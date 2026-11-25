// Lines out of a stream of bytes (lines.hpp).
#include "lines.hpp"

#include <utility>

namespace client {

LineReader::LineReader(Read read) : read_(std::move(read)) {}

bool LineReader::has_line() const {
    return buffer_.find('\n', start_ + searched_) != std::string::npos;
}

bool LineReader::next(std::string& line) {
    for (;;) {
        const std::size_t end = buffer_.find('\n', start_ + searched_);
        if (end != std::string::npos) {
            const std::size_t stop = end > start_ && buffer_[end - 1] == '\r' ? end - 1 : end;
            line.assign(buffer_, start_, stop - start_);
            start_ = end + 1;
            searched_ = 0;
            last_had_end_ = true;
            return true;
        }
        if (ended_) {
            if (start_ == buffer_.size()) return false;
            last_had_end_ = false;
            line.assign(buffer_, start_, std::string::npos);
            start_ = buffer_.size();
            searched_ = 0;
            return true;
        }
        // Keep only the unfinished line, then read more after it.
        buffer_.erase(0, start_);
        start_ = 0;
        searched_ = buffer_.size();
        char chunk[16384];
        const std::size_t got = read_(chunk, sizeof chunk);
        if (got == 0) {
            ended_ = true;
        } else {
            buffer_.append(chunk, got);
        }
    }
}

}  // namespace client
