#include "character_db.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <optional>

namespace {
constexpr std::array<uint8_t, 2> races{0, 1};  // male, female
constexpr std::array<uint8_t, 7> faces{1, 8, 15, 22, 29, 36, 43};
constexpr std::array<uint8_t, 5> hairs{0, 5, 10, 15, 20};
constexpr uint8_t last_stone = 11;  // garnet to turquoise
constexpr size_t max_name_length = 20;  // characters, not bytes

template <typename T, size_t N>
bool listed(const std::array<T, N>& list, T value) {
  return std::find(list.begin(), list.end(), value) != list.end();
}

// Characters that show as nothing or change how the text around them reads
// (Unicode format characters, the Hangul fillers that render blank, the
// replacement character).
bool hidden(char32_t c) {
  constexpr std::array<std::pair<char32_t, char32_t>, 20> ranges{{
      {0x00AD, 0x00AD},   {0x0600, 0x0605},   {0x061C, 0x061C},   {0x06DD, 0x06DD}, {0x070F, 0x070F},
      {0x08E2, 0x08E2},   {0x115F, 0x1160},   {0x180E, 0x180E},   {0x200B, 0x200F}, {0x202A, 0x202E},
      {0x2060, 0x206F},   {0x3164, 0x3164},   {0xFEFF, 0xFEFF},   {0xFFA0, 0xFFA0}, {0xFFF9, 0xFFFD},
      {0x110BD, 0x110BD}, {0x110CD, 0x110CD}, {0x1BCA0, 0x1BCA3}, {0x1D173, 0x1D17A}, {0xE0000, 0xE007F},
  }};
  return std::any_of(ranges.begin(), ranges.end(), [c](const auto& r) { return c >= r.first && c <= r.second; });
}

bool whitespace_or_control(char32_t c) {
  return c <= 0x20 || (c >= 0x7F && c <= 0xA0) || c == 0x1680 || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 ||
         c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

// The code points of `text`, or nothing when it is not UTF-8.
std::optional<std::u32string> decode(const std::string& text) {
  std::u32string out;
  for (size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i]);
    const size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
    if (length == 0 || i + length > text.size()) return std::nullopt;
    char32_t c = length == 1 ? lead : lead & (0x7F >> length);
    for (size_t k = 1; k < length; ++k) {
      const auto next = static_cast<unsigned char>(text[i + k]);
      if ((next & 0xC0) != 0x80) return std::nullopt;
      c = (c << 6) | (next & 0x3F);
    }
    out += c;
    i += length;
  }
  return out;
}

// Names the server speaks as ("SERVER" whispers, "Staff" in a clan, "GM").
bool reserved(const std::string& name) {
  std::string lower(name);
  std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
  return lower == "server" || lower == "system" || lower == "staff" || lower == "gm";
}
}  // namespace

bool CharacterDb::valid_looks(uint8_t race, uint8_t face, uint8_t hair, uint8_t stone) {
  return listed(races, race) && listed(faces, face) && listed(hairs, hair) && stone <= last_stone;
}

bool CharacterDb::valid_name(const std::string& name) {
  const auto characters = decode(name);
  if (!characters || characters->empty() || characters->size() > max_name_length || reserved(name)) return false;
  return std::none_of(characters->begin(), characters->end(),
                      [](char32_t c) { return whitespace_or_control(c) || hidden(c); });
}
