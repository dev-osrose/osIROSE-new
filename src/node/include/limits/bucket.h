#pragma once

#include <chrono>

namespace Node {

using Clock = std::chrono::steady_clock;

// At most `burst` at once, refilled at `per_second`.
struct Rate {
  double burst;
  double per_second;
};

// The tokens left as of `at`.
struct Bucket {
  double tokens;
  Clock::time_point at;
};

Bucket full(Rate rate, Clock::time_point now);

// Takes a token if one is left.
bool take(Bucket& bucket, Rate rate, Clock::time_point now);

// Reserves a token and says how long until it is there (zero: now).
Clock::duration reserve(Bucket& bucket, Rate rate, Clock::time_point now);

}  // namespace Node
