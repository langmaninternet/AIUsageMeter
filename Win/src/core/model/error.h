#pragma once

#include <expected>
#include <string>

namespace aum {

enum class ErrorCode {
    NotInstalled,     // CLI / data directory not found
    NotAuthenticated, // no credential
    TokenExpired,     // credential expired (the app does not refresh it)
    Network,          // connection error, timeout
    Http,             // non-2xx HTTP status
    Parse,            // malformed data
    Io,               // file read/write error
    NoData,           // works, but no data yet
    Unsupported,
    Internal,
};

// Error returned via std::expected. `message` never contains a token or secret data.
struct Error {
    ErrorCode code = ErrorCode::Internal;
    std::string message;
    int httpStatus = 0;
};

template <class T> using Result = std::expected<T, Error>;

inline std::unexpected<Error> fail(ErrorCode code, std::string message, int httpStatus = 0) {
    return std::unexpected(Error{code, std::move(message), httpStatus});
}

const char* toString(ErrorCode code);

} // namespace aum
