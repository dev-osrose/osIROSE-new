#pragma once

#include <sqlpp23/core/basic/parameterized_verbatim.h>
#include <sqlpp23/core/function/concat.h>

#include <string>

namespace Core {
// True where the stored hash is SHA2(password + salt, 256). The client's
// password goes in as a value the database driver escapes, never as SQL text.
template <typename PasswordColumn, typename SaltColumn>
auto password_matches(const PasswordColumn& password, const SaltColumn& salt, const std::string& clear) {
  return password == sqlpp::parameterized_verbatim<sqlpp::text>("SHA2(", sqlpp::concat(clear, salt), ", 256)");
}
}  // namespace Core
