#pragma once

#include <cstddef>
#include <string>

namespace Chat {

// The longest chat line or shout passed on (bytes): the original's 129,
// what the public client's chat buffers hold.
constexpr size_t max_line = 129;

// `text` cut to `max` bytes, not inside a UTF-8 character.
std::string cut(const std::string& text, size_t max);
// `text` cut to max_line bytes.
std::string line(const std::string& text);

}  // namespace Chat
