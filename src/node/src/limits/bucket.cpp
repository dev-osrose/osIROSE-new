#include "limits/bucket.h"

#include <algorithm>

namespace Node {
namespace {
void refill(Bucket& bucket, Rate rate, Clock::time_point now) {
  if (now <= bucket.at) return;
  const std::chrono::duration<double> passed = now - bucket.at;
  bucket.tokens = std::min(rate.burst, bucket.tokens + passed.count() * rate.per_second);
  bucket.at = now;
}
}  // namespace

Bucket full(Rate rate, Clock::time_point now) { return {rate.burst, now}; }

bool take(Bucket& bucket, Rate rate, Clock::time_point now) {
  refill(bucket, rate, now);
  if (bucket.tokens < 1) return false;
  bucket.tokens -= 1;
  return true;
}

Clock::duration reserve(Bucket& bucket, Rate rate, Clock::time_point now) {
  refill(bucket, rate, now);
  bucket.tokens -= 1;
  if (bucket.tokens >= 0) return Clock::duration::zero();
  return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(-bucket.tokens / rate.per_second));
}

}  // namespace Node
