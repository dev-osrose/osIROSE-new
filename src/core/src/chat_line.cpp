#include "chat_line.h"

std::string Chat::cut(const std::string& text, size_t max) {
  if (text.size() <= max) return text;
  size_t end = max;
  // Back to the start of a character: UTF-8 continuation bytes are 10xxxxxx.
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
  return text.substr(0, end);
}

std::string Chat::line(const std::string& text) { return cut(text, max_line); }
