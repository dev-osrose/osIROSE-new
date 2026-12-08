#pragma once

#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>

namespace Node {

// The connections open now, in all and by address.
struct Admission {
  std::mutex mutex;
  size_t total = 0;
  std::unordered_map<std::string, size_t> by_address;
};

// Counts a connection from `address`, or refuses it and counts nothing.
// A limit of 0 is none.
bool admit(Admission& admission, const std::string& address, size_t max_total, size_t max_per_address);

void release(Admission& admission, const std::string& address);

}  // namespace Node
