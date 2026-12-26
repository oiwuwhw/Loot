#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace scan {

inline constexpr size_t kMinFixedBytes = 4;

struct Pattern {
    std::vector<uint8_t> bytes;
    std::vector<uint8_t> mask;  // 0xFF where the byte must match, 0x00 for a wildcard
};

// Parses "48 8B ?? 05". A token is two hex digits, "??" or "?" (both wildcards).
// Returns nullopt for a malformed token, an empty pattern, or fewer than kMinFixedBytes fixed bytes.
std::optional<Pattern> ParsePattern(std::string_view text);

// Offsets from `data` of at most `maxHits` matches, ascending. Only offsets that are a
// multiple of `alignment` (at least 1) are tested; arm64 instructions are 4-byte aligned.
std::vector<size_t> FindAll(const uint8_t* data, size_t size, const Pattern& pattern,
                            size_t maxHits, size_t alignment = 1);

}  // namespace scan
