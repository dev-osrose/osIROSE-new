#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// What a clan mark upload has to be, checked before it is kept and sent to
// every member's and onlooker's client: one gzip member (nothing after it)
// of at most `file_max` bytes once inflated, holding what the game makes: a
// 20 x 20 BMP, one plane, 24 or 32 bits, not compressed, its pixels inside
// the file. The CRC the client sends is of that BMP; it is worked out here
// instead of taken.
namespace ClanMark {

// The most an upload may be (what the client sends at most).
constexpr size_t upload_max = 1000;
// The most an inflated mark may be (a 20 x 20 BMP is 1254 bytes at 24 bits,
// 1654 at 32).
constexpr size_t file_max = 4096;

// The BMP's CRC, for an upload that is a mark; none for anything else.
std::optional<uint16_t> checked(std::span<const uint8_t> upload);
// Whether `file` is a mark (a BMP as above).
bool is_mark(std::span<const uint8_t> file);
// The client's classCRC::DataCRC16: CRC-16/ARC (reflected 0x8005, from 0).
uint16_t crc16(std::span<const uint8_t> data);

}  // namespace ClanMark
