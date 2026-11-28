#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace aum::jwt {

// Base64url (RFC 4648 §5), padding optional. nullopt on invalid input.
std::optional<std::string> base64UrlDecode(std::string_view in);

// The `exp` claim (Unix seconds) of a JWT, read from its payload without verifying the signature.
// Only used to skip a token that is about to expire; the token itself is never logged or stored.
std::optional<std::int64_t> expiry(std::string_view token);

} // namespace aum::jwt
