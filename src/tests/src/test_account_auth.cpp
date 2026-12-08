#include "gtest/gtest.h"

#include "account_auth.h"

#include <set>
#include <string>

TEST(AccountAuth, ATokenIs64HexCharacters) {
  const auto token = Core::make_token();
  ASSERT_EQ(64u, token.size());
  EXPECT_EQ(std::string::npos, token.find_first_not_of("0123456789abcdef")) << token;
}

TEST(AccountAuth, TokensDiffer) {
  std::set<std::string> tokens;
  for (int i = 0; i < 1000; ++i) tokens.insert(Core::make_token());
  EXPECT_EQ(1000u, tokens.size());
}
