// The Anthropic backend's HTTP calls. The only file in the repository that includes libcurl, and the
// one place in the engine allowed to wait on the clock (between retries). The API key is sent in a
// header and appears in no message, exception or log: libcurl's verbose output is never turned on.
//
// Given a text function, a call asks for a streamed reply and feeds the body to an
// AnthropicStreamReader as libcurl receives it (design section 11); given none, it makes the
// whole-reply call of stage two. The key check (design section 13) asks about each model with a GET
// that shares the headers, the tries and the words of an error with those calls.
#include <chrono>
#include <cstddef>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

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

// What one call came back with.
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
// aborts the transfer; call_once rethrows it once curl_easy_perform has returned.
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

// One call: a POST of `body`, or a GET when it is null. With a `reader`, the reply is streamed: a 200
// reply's body is fed to it.
Reply call_once(const AnthropicConfig& cfg, const std::string& url, const std::string* body,
                AnthropicStreamReader* reader) {
    // Everything the handle points at is declared before it, so it outlives curl_easy_cleanup
    // (libcurl may write to the error buffer until then).
    Reply reply;
    StreamSink sink;
    char error[CURL_ERROR_SIZE] = {};
    HeaderList headers;
    if (!headers.append("x-api-key: " + cfg.api_key) ||
        !headers.append(std::string("anthropic-version: ") + detail::api_version))
        throw ModelError("could not build the request headers");
    if (body && (!headers.append("content-type: application/json") ||
                 !headers.append("Expect:")))  // send the body at once instead of waiting for "100 Continue"
        throw ModelError("could not build the request headers");

    EasyHandle easy;
    if (!easy.handle) throw ModelError("could not start a libcurl transfer");
    CURL* h = easy.handle;
    curl_easy_setopt(h, CURLOPT_URL, url.c_str());
    curl_easy_setopt(h, CURLOPT_HTTPHEADER, headers.list);
    if (body) {
        curl_easy_setopt(h, CURLOPT_POST, 1L);
        curl_easy_setopt(h, CURLOPT_POSTFIELDS, body->data());
        curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body->size()));
    } else {
        curl_easy_setopt(h, CURLOPT_HTTPGET, 1L);
    }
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

// Runs `once`, which makes one call and returns its Reply, up to max_retries more times while the
// provider is busy or failing or no connection can be made, waiting between tries. Returns the last
// Reply. Once a byte of a streamed reply has arrived there is no other try: text may already have
// been passed on, and a second reply would pass different text.
template <typename Once>
Reply call_with_tries(const AnthropicConfig& cfg, Once once) {
    const int max_retries = cfg.max_retries > 0 ? cfg.max_retries : 0;
    for (int retry = 0;; ++retry) {
        Reply reply = once();
        const bool retryable = !reply.streamed && (reply.code == CURLE_OK ? detail::should_retry_status(reply.status)
                                                                          : retryable_failure(reply));
        if (!retryable || retry >= max_retries) return reply;
        const int wait = detail::retry_delay_seconds(retry, reply.retry_after);
        std::this_thread::sleep_for(std::chrono::seconds(wait));
    }
}

// The words for a call that failed before a whole reply arrived.
std::string not_reached(const Reply& r) {
    return "could not reach the Anthropic API: " + r.error;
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
    if (const std::string problem = detail::key_problem(cfg_.api_key); !problem.empty()) throw ModelError(problem);
    const bool stream = static_cast<bool>(on_text);  // a function given means a stream
    const std::string body = anthropic_request_json(req, cfg_, stream);
    const std::string url = detail::messages_url(cfg_.base_url);
    init_curl();

    // A fresh reader for each try. The tally takes successful replies only: the reader adds to it when
    // finish() returns, and anthropic_parse_response when it returns.
    std::optional<AnthropicStreamReader> reader;
    const Reply reply = call_with_tries(cfg_, [&] {
        if (stream) reader.emplace(on_text, &usage_);
        return call_once(cfg_, url, &body, reader ? &*reader : nullptr);
    });
    if (reply.streamed) {
        if (reply.code != CURLE_OK) throw ModelError("the Anthropic stream broke off: " + reply.error);
        return reader->finish();
    }
    if (reply.code != CURLE_OK) throw ModelError(not_reached(reply));
    if (reply.status != 200) throw ModelError(detail::status_error(reply.status, reply.body));
    return reader ? reader->finish() : anthropic_parse_response(reply.body, &usage_);
}

KeyCheck anthropic_check_key(const AnthropicConfig& cfg, const std::vector<std::string>& models) {
    if (const std::optional<KeyCheck> refused = detail::refused_unsent(cfg.api_key, models)) return *refused;
    try {
        init_curl();
        for (const std::string& model : detail::each_once(models)) {
            const std::string url = detail::model_url(cfg.base_url, model);
            const Reply reply = call_with_tries(cfg, [&] { return call_once(cfg, url, nullptr, nullptr); });
            if (reply.code != CURLE_OK) return KeyCheck{KeyState::Unreachable, not_reached(reply)};
            const KeyCheck check = detail::key_check_of(reply.status, reply.body);
            if (check.state != KeyState::Accepted) return check;
        }
    } catch (const ModelError& e) {  // libcurl could not be started, so nothing was asked
        return KeyCheck{KeyState::Unreachable, e.what()};
    }
    return KeyCheck{KeyState::Accepted, {}};
}

}  // namespace engine
