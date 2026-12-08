#include "items/bank_password.h"

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/rand.h>

#include <charconv>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace Items {
namespace {
using Bytes = std::vector<uint8_t>;

struct Cost {
  uint32_t memory_kib, passes, lanes;
};
constexpr Cost cost{8192, 2, 1};      // a few milliseconds
constexpr Cost most{65536, 10, 4};    // a stored hash asking for more is no hash of ours
constexpr size_t salt_size = 16, hash_size = 32;
constexpr std::string_view prefix = "$argon2id$v=19$";
constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// Base64 without padding, as PHC strings have it.
std::string encode(const Bytes& bytes) {
  std::string out;
  uint32_t bits = 0;
  int held = 0;
  for (const auto byte : bytes) {
    bits = (bits << 8) | byte;
    held += 8;
    while (held >= 6) out += alphabet[(bits >> (held -= 6)) & 0x3f];
  }
  if (held > 0) out += alphabet[(bits << (6 - held)) & 0x3f];
  return out;
}

std::optional<Bytes> decode(std::string_view text) {
  Bytes out;
  uint32_t bits = 0;
  int held = 0;
  for (const auto c : text) {
    const auto value = alphabet.find(c);
    if (value == std::string_view::npos) return std::nullopt;
    bits = (bits << 6) | static_cast<uint32_t>(value);
    held += 6;
    if (held >= 8) out.push_back(static_cast<uint8_t>(bits >> (held -= 8)));
  }
  return out;
}

std::optional<Bytes> argon2id(const std::string& password, const Bytes& salt, Cost with, size_t size) {
  const std::unique_ptr<EVP_KDF, decltype(&EVP_KDF_free)> kdf{EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr),
                                                              EVP_KDF_free};
  if (!kdf) return std::nullopt;
  const std::unique_ptr<EVP_KDF_CTX, decltype(&EVP_KDF_CTX_free)> ctx{EVP_KDF_CTX_new(kdf.get()), EVP_KDF_CTX_free};
  if (!ctx) return std::nullopt;
  uint32_t threads = 1;
  OSSL_PARAM params[] = {
      OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_PASSWORD, const_cast<char*>(password.data()), password.size()),
      OSSL_PARAM_construct_octet_string(OSSL_KDF_PARAM_SALT, const_cast<uint8_t*>(salt.data()), salt.size()),
      OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER, &with.passes),
      OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &with.memory_kib),
      OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES, &with.lanes),
      OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_THREADS, &threads),
      OSSL_PARAM_construct_end()};
  Bytes out(size);
  if (EVP_KDF_derive(ctx.get(), out.data(), out.size(), params) != 1) return std::nullopt;
  return out;
}

// "m=8192,t=2,p=1", within what we would ever ask for.
std::optional<Cost> parse_cost(std::string_view text) {
  Cost found{};
  for (auto [key, value] : {std::pair{"m=", &found.memory_kib}, {"t=", &found.passes}, {"p=", &found.lanes}}) {
    if (!text.starts_with(key)) return std::nullopt;
    text.remove_prefix(2);
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), *value);
    if (error != std::errc{}) return std::nullopt;
    text.remove_prefix(static_cast<size_t>(end - text.data()));
    if (!text.empty()) {
      if (text.front() != ',') return std::nullopt;
      text.remove_prefix(1);
    }
  }
  const bool sane = text.empty() && found.memory_kib >= 8 * found.lanes && found.memory_kib <= most.memory_kib &&
                    found.passes >= 1 && found.passes <= most.passes && found.lanes >= 1 && found.lanes <= most.lanes;
  return sane ? std::optional{found} : std::nullopt;
}
}  // namespace

std::string hash_password(const std::string& password) {
  Bytes salt(salt_size);
  if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1) return {};
  const auto hash = argon2id(password, salt, cost, hash_size);
  if (!hash) return {};
  return std::string{prefix} + "m=" + std::to_string(cost.memory_kib) + ",t=" + std::to_string(cost.passes) +
         ",p=" + std::to_string(cost.lanes) + "$" + encode(salt) + "$" + encode(*hash);
}

bool password_matches(const std::string& password, const std::string& hash) {
  std::string_view text{hash};
  if (!text.starts_with(prefix)) return false;
  text.remove_prefix(prefix.size());
  const auto first = text.find('$');
  const auto second = first == std::string_view::npos ? first : text.find('$', first + 1);
  if (second == std::string_view::npos) return false;
  const auto with = parse_cost(text.substr(0, first));
  const auto salt = decode(text.substr(first + 1, second - first - 1));
  const auto expected = decode(text.substr(second + 1));
  if (!with || !salt || !expected || salt->size() < 8 || expected->size() < 16 || expected->size() > 64) return false;
  const auto made = argon2id(password, *salt, *with, expected->size());
  return made && CRYPTO_memcmp(made->data(), expected->data(), expected->size()) == 0;
}

bool password_allowed(const std::string& password) {
  if (password.size() > password_max) return false;
  for (const unsigned char c : password) {
    if (c < 0x21 || c > 0x7e) return false;
  }
  return true;
}
}  // namespace Items
