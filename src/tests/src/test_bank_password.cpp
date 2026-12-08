#include "gtest/gtest.h"

#include "items/bank_password.h"

// A bank password is kept as an argon2id hash with its own salt (a PHC
// string), never as given.

TEST(BankPassword, AHashMatchesOnlyItsPassword) {
  const auto hash = Items::hash_password("open sesame");
  EXPECT_EQ(0u, hash.rfind("$argon2id$v=19$m=8192,t=2,p=1$", 0)) << hash;
  EXPECT_EQ(std::string::npos, hash.find("open sesame"));
  EXPECT_TRUE(Items::password_matches("open sesame", hash));
  EXPECT_FALSE(Items::password_matches("open sesame!", hash));
  EXPECT_FALSE(Items::password_matches("", hash));
}

TEST(BankPassword, EachHashHasItsOwnSalt) {
  const auto first = Items::hash_password("same");
  const auto second = Items::hash_password("same");
  EXPECT_NE(first, second);
  EXPECT_TRUE(Items::password_matches("same", second));
}

TEST(BankPassword, AHashFromElsewhereStillMatches) {
  // Made by the reference argon2 tool, with this server's settings.
  const std::string made = "$argon2id$v=19$m=8192,t=2,p=1$c29tZXNhbHQxMjM0NTY$eubHQeRAqs1b1a2cLMr10V//HUbLGKlLPpBILNnpkUI";
  EXPECT_TRUE(Items::password_matches("hunter22", made));
}

TEST(BankPassword, NotAHashMatchesNothing) {
  EXPECT_FALSE(Items::password_matches("x", ""));
  EXPECT_FALSE(Items::password_matches("x", "x"));
  EXPECT_FALSE(Items::password_matches("x", "$argon2id$v=19$m=8192,t=2,p=1$!!$!!"));
  EXPECT_FALSE(Items::password_matches("x", "$argon2id$v=19$m=99999999,t=2,p=1$c29tZXNhbHQxMjM0NTY$eubHQeRAqs1b1a2cLMr10V//HUbLGKlLPpBILNnpkUI"));
}

TEST(BankPassword, PrintableAsciiUpTo32Bytes) {
  EXPECT_TRUE(Items::password_allowed("Abc!~123"));
  EXPECT_TRUE(Items::password_allowed(std::string(32, 'a')));
  EXPECT_FALSE(Items::password_allowed(std::string(33, 'a')));
  EXPECT_FALSE(Items::password_allowed("with space"));
  EXPECT_FALSE(Items::password_allowed("caf\xc3\xa9"));
}
