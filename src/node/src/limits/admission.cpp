#include "limits/admission.h"

namespace Node {

bool admit(Admission& admission, const std::string& address, size_t max_total, size_t max_per_address) {
  std::lock_guard<std::mutex> lock(admission.mutex);
  auto& from_address = admission.by_address[address];
  if ((max_total && admission.total >= max_total) || (max_per_address && from_address >= max_per_address)) {
    if (from_address == 0) admission.by_address.erase(address);
    return false;
  }
  ++admission.total;
  ++from_address;
  return true;
}

void release(Admission& admission, const std::string& address) {
  std::lock_guard<std::mutex> lock(admission.mutex);
  const auto it = admission.by_address.find(address);
  if (it == admission.by_address.end()) return;
  --admission.total;
  if (--it->second == 0) admission.by_address.erase(it);
}

}  // namespace Node
