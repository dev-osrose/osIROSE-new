#pragma once

#include <string>

// A bank's password, kept as an argon2id hash (a PHC string with its own
// salt: $argon2id$v=19$m=8192,t=2,p=1$salt$hash),
// never as given. Checking one takes a few milliseconds.
namespace Items {
constexpr size_t password_max = 32;  // bytes, printable ASCII

std::string hash_password(const std::string& password);
bool password_matches(const std::string& password, const std::string& hash);
// A password as the client may send it: printable ASCII, at most 32 bytes.
bool password_allowed(const std::string& password);
}  // namespace Items
