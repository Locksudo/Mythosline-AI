// The Anthropic backend's HTTP call. The only file in the repository that includes libcurl, and the
// one place in the engine allowed to wait on the clock (between retries). The API key is sent in a
// header and appears in no message, exception or log: libcurl's verbose output is never turned on.
//
// Given a text function, a call asks for a streamed reply and feeds the body to an
// AnthropicStreamReader as libcurl receives it (design section 11); given none, it makes the
// whole-reply call of stage two.
#include <chrono>
#include <cstddef>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <curl/curl.h>

#include "anthropic_detail.hpp"
#include "engine/anthropic_backend.hpp"

namespace engine {
namespace {

namespace detail = anthropic_detail;

// curl_global_init once per process, on first use; curl_global_cleanup when the process exits.
struct CurlGlobal {
    CURLcode code;
    CurlGlobal() : code(curl_global_init(CURL_GLOBAL_DEFAULT)) {}
    ~CurlGlobal() {
        if (code == CURLE_OK) curl_global_cleanup();
    }
    CurlGlobal(const CurlGlobal&) = delete;
    CurlGlobal& operator=(const CurlGlobal&) = delete;
};

void init_curl() {
    static const CurlGlobal global;
    if (global.code != CURLE_OK) throw ModelError("could not initialise libcurl");
}

struct EasyHandle {
    CURL* handle = curl_easy_init();
    ~EasyHandle() {
        if (handle) curl_easy_cleanup(handle);
    }
    EasyHandle() = default;
    EasyHandle(const EasyHandle&) = delete;
    EasyHandle& operator=(const EasyHandle&) = delete;
};

struct HeaderList {
    curl_slist* list = nullptr;
    ~HeaderList() { curl_slist_free_all(list); }
    HeaderList() = default;
    HeaderList(const HeaderList&) = delete;
    HeaderList& operator=(const HeaderList&) = delete;
    bool append(const std::string& line) {
        curl_slist* grown = curl_slist_append(list, line.c_str());
        if (!grown) return false;
        list = grown;
        return true;
    }
};

// What one POST came back with.
struct Reply {
    CURLcode code = CURLE_OK;
    std::string error;       // libcurl's description of the failure when code is not CURLE_OK
    bool connected = false;  // a connection to the server was made
    long status = 0;         // HTTP status, 0 when none arrived
    std::string body;         // the body, except a streamed 200 reply's, which went to the reader
    std::string retry_after;  // value of the retry-after header, empty when there was none
    bool streamed = false;    // a byte of a 200 reply's body was fed to the stream reader
};

// Where a streamed call's body goes: a 200 reply's to the reader, any other's to Reply::body for
// its error message.
struct StreamSink {
    CURL* handle = nullptr;
    AnthropicStreamReader* reader = nullptr;
    Reply* reply = nullptr;
    std::exception_ptr error;  // what feeding the reader threw, rethrown once the transfer has ended
};

bool equals_ignoring_case(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char x = a[i];
        char y = b[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

// libcurl callbacks are C: no exception may leave them. Returning a short count aborts the transfer.
std::size_t write_body(char* data, std::size_t size, std::size_t count, void* user) {
    try {
        static_cast<std::string*>(user)->append(data, size * count);
        return size * count;
    } catch (...) {
        return 0;
    }
}

// An exception from the reader (or from the text function it calls) is kept, and the short count
// aborts the transfer; post_once rethrows it once curl_easy_perform has returned.
std::size_t write_stream(char* data, std::size_t size, std::size_t count, void* user) {
    auto* sink = static_cast<StreamSink*>(user);
    const std::size_t n = size * count;
    long status = 0;
    if (n == 0 || curl_easy_getinfo(sink->handle, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK || status != 200)
        return write_body(data, size, count, &sink->reply->body);
    try {
        sink->reply->streamed = true;
        sink->reader->feed(std::string_view(data, n));
        return n;
    } catch (...) {
        sink->error = std::current_exception();
        return 0;
    }
}

std::size_t read_header(char* data, std::size_t size, std::size_t count, void* user) {
    try {
        auto* reply = static_cast<Reply*>(user);
        const std::string_view line(data, size * count);
        // A status line starts a new response (for example after "100 Continue"); forget the last one's.
        if (line.substr(0, 5) == "HTTP/") reply->retry_after.clear();
        const std::size_t colon = line.find(':');
        if (colon != std::string_view::npos && equals_ignoring_case(line.substr(0, colon), "retry-after"))
            reply->retry_after = std::string(line.substr(colon + 1));
        return size * count;
    } catch (...) {
        return 0;
    }
}

// One POST. With a `reader`, the reply is streamed: a 200 reply's body is fed to it.
Reply post_once(const AnthropicConfig& cfg, const std::string& url, const std::string& body,
                AnthropicStreamReader* reader) {
    // Everything the handle points at is declared before it, so it outlives curl_easy_cleanup
    // (libcurl may write to the error buffer until then).
    Reply reply;
    StreamSink sink;
    char error[CURL_ERROR_SIZE] = {};
    HeaderList headers;
    if (!headers.append("x-api-key: " + cfg.api_key) ||
        !headers.append(std::string("anthropic-version: ") + detail::api_version) ||
        !headers.append("content-type: application/json") ||
        !headers.append("Expect:"))  // send the body at once instead of waiting for "100 Continue"
        throw ModelError("could not build the request headers");

    EasyHandle easy;
    if (!easy.handle) throw ModelError("could not start a libcurl transfer");
    CURL* h = easy.handle;
    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers.list);
    curl_easy_setopt(h, CURLOPT_POST, 1L);
    curl_easy_setopt(h, CURLOPT_POSTFIELDS, body.data());
    curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    if (reader) {
        // A stream has no limit on its whole length. It fails after timeout_seconds with nothing
        // arriving (under 1 byte a second for that long), and connecting is limited to the same time.
        sink.handle = h;
        sink.reader = reader;
        sink.reply = &reply;
        curl_easy_setopt(h, CURLOPT_TIMEOUT, 0L);
        curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, cfg.timeout_seconds);
        curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, cfg.timeout_seconds);
        curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, write_stream);
        curl_easy_setopt(h, CURLOPT_WRITEDATA, &sink);
    } else {
        curl_easy_setopt(h, CURLOPT_TIMEOUT, cfg.timeout_seconds);
        curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, write_body);
        curl_easy_setopt(h, CURLOPT_WRITEDATA, &reply.body);
    }
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_ERRORBUFFER, error);
    curl_easy_setopt(h, CURLOPT_HEADERFUNCTION, read_header);
    curl_easy_setopt(h, CURLOPT_HEADERDATA, &reply);
    // Certificate verification is libcurl's default and is never turned off.

    reply.code = curl_easy_perform(h);
    if (sink.error) std::rethrow_exception(sink.error);  // what the reader or the text function threw
    if (reply.code != CURLE_OK) {
        reply.error = error[0] ? std::string(error) : std::string(curl_easy_strerror(reply.code));
        while (!reply.error.empty() && (reply.error.back() == '\n' || reply.error.back() == '\r'))
            reply.error.pop_back();
    }
    long status = 0;
    if (curl_easy_getinfo(h, CURLINFO_RESPONSE_CODE, &status) == CURLE_OK) reply.status = status;
    curl_off_t connect_time = 0;
    if (curl_easy_getinfo(h, CURLINFO_CONNECT_TIME_T, &connect_time) == CURLE_OK)
        reply.connected = connect_time > 0;
    return reply;
}

// A transfer that failed before a whole reply arrived, in a way worth trying again.
bool retryable_failure(const Reply& r) {
    switch (r.code) {
    case CURLE_COULDNT_RESOLVE_PROXY:
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_CONNECT:
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_SEND_ERROR:
    case CURLE_RECV_ERROR:
    case CURLE_GOT_NOTHING:
    case CURLE_PARTIAL_FILE:
    case CURLE_HTTP2:
    case CURLE_HTTP2_STREAM:
        return true;
    case CURLE_OPERATION_TIMEDOUT:
        // Timed out while connecting. A reply that is merely slow is not sent again.
        return !r.connected;
    default:
        return false;
    }
}

}  // namespace

AnthropicBackend::AnthropicBackend(AnthropicConfig cfg) : cfg_(std::move(cfg)) {}

bool AnthropicBackend::available() {
    return true;
}

const AnthropicUsage& AnthropicBackend::usage() const {
    return usage_;
}

Response AnthropicBackend::complete(const Request& req, const TextFunction& on_text) {
    if (cfg_.api_key.empty()) throw ModelError("no Anthropic API key was given");
    if (cfg_.api_key.find_first_of("\r\n") != std::string::npos)
        throw ModelError("the Anthropic API key contains a line break");
    const bool stream = static_cast<bool>(on_text);  // a function given means a stream
    const std::string body = anthropic_request_json(req, cfg_, stream);
    const std::string url = detail::messages_url(cfg_.base_url);
    init_curl();

    const int max_retries = cfg_.max_retries > 0 ? cfg_.max_retries : 0;
    for (int retry = 0;; ++retry) {
        // A fresh reader for each try. The tally takes successful replies only: the reader adds to it
        // when finish() returns, and anthropic_parse_response when it returns.
        std::optional<AnthropicStreamReader> reader;
        if (stream) reader.emplace(on_text, &usage_);
        const Reply reply = post_once(cfg_, url, body, reader ? &*reader : nullptr);
        if (reply.streamed) {
            // Text may already have been passed on, and a second try would pass different text, so
            // nothing is retried from here.
            if (reply.code != CURLE_OK) throw ModelError("the Anthropic stream broke off: " + reply.error);
            return reader->finish();
        }
        if (reply.code == CURLE_OK && reply.status == 200)
            return reader ? reader->finish() : anthropic_parse_response(reply.body, &usage_);

        const bool retryable = reply.code == CURLE_OK ? detail::should_retry_status(reply.status)
                                                      : retryable_failure(reply);
        if (retryable && retry < max_retries) {
            const int wait = detail::retry_delay_seconds(retry, reply.retry_after);
            std::this_thread::sleep_for(std::chrono::seconds(wait));
            continue;
        }
        if (reply.code != CURLE_OK) throw ModelError("could not reach the Anthropic API: " + reply.error);
        throw ModelError(detail::status_error(reply.status, reply.body));
    }
}

}  // namespace engine
