#include "util/jwt.h"

#include "util/json.h"

namespace aum::jwt {

std::optional<std::string> base64UrlDecode(std::string_view in) {
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') {
            return c - 'A';
        }
        if (c >= 'a' && c <= 'z') {
            return c - 'a' + 26;
        }
        if (c >= '0' && c <= '9') {
            return c - '0' + 52;
        }
        if (c == '-' || c == '+') {
            return 62;
        }
        if (c == '_' || c == '/') {
            return 63;
        }
        return -1;
    };
    while (!in.empty() && in.back() == '=') {
        in.remove_suffix(1);
    }
    if (in.size() % 4 == 1) {
        return std::nullopt;
    }
    std::string out;
    out.reserve(in.size() * 3 / 4);
    unsigned buf = 0;
    int bits = 0;
    for (char c : in) {
        int v = value(c);
        if (v < 0) {
            return std::nullopt;
        }
        buf = (buf << 6) | static_cast<unsigned>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((buf >> bits) & 0xFF);
        }
    }
    return out;
}

std::optional<std::int64_t> expiry(std::string_view token) {
    auto a = token.find('.');
    if (a == std::string_view::npos) {
        return std::nullopt;
    }
    auto b = token.find('.', a + 1);
    if (b == std::string_view::npos) {
        return std::nullopt;
    }
    auto payload = base64UrlDecode(token.substr(a + 1, b - a - 1));
    if (!payload) {
        return std::nullopt;
    }
    auto claims = json::parse(*payload);
    if (!claims) {
        return std::nullopt;
    }
    return (*claims)["exp"].getInt();
}

} // namespace aum::jwt
