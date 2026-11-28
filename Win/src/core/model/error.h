#pragma once

#include <expected>
#include <string>

namespace aum {

enum class ErrorCode {
    NotInstalled,     // không tìm thấy CLI / thư mục dữ liệu
    NotAuthenticated, // không có credential
    TokenExpired,     // credential hết hạn (app không tự refresh)
    Network,          // lỗi kết nối, timeout
    Http,             // HTTP status khác 2xx
    Parse,            // dữ liệu sai định dạng
    Io,               // lỗi đọc/ghi file
    NoData,           // chạy được nhưng chưa có số liệu
    Unsupported,
    Internal,
};

// Lỗi trả qua std::expected. `message` không bao giờ chứa token hay dữ liệu bí mật.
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
