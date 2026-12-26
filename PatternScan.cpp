#include "PatternScan.h"

namespace scan {
namespace {

int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

}  // namespace

std::optional<Pattern> ParsePattern(std::string_view text) {
    Pattern pattern;
    size_t fixed = 0;
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == ' ') {
            ++i;
            continue;
        }
        size_t j = i;
        while (j < text.size() && text[j] != ' ') ++j;
        const std::string_view token = text.substr(i, j - i);
        i = j;

        if (token == "?" || token == "??") {
            pattern.bytes.push_back(0);
            pattern.mask.push_back(0x00);
            continue;
        }
        if (token.size() != 2) return std::nullopt;
        const int high = HexValue(token[0]);
        const int low = HexValue(token[1]);
        if (high < 0 || low < 0) return std::nullopt;
        pattern.bytes.push_back(static_cast<uint8_t>((high << 4) | low));
        pattern.mask.push_back(0xFF);
        ++fixed;
    }
    if (pattern.bytes.empty() || fixed < kMinFixedBytes) return std::nullopt;
    return pattern;
}

std::vector<size_t> FindAll(const uint8_t* data, size_t size, const Pattern& pattern,
                            size_t maxHits, size_t alignment) {
    std::vector<size_t> hits;
    const size_t length = pattern.bytes.size();
    if (!data || length == 0 || length > size || maxHits == 0 || alignment == 0) return hits;

    const size_t last = size - length;
    for (size_t pos = 0;; pos += alignment) {
        size_t k = 0;
        while (k < length && (data[pos + k] & pattern.mask[k]) == pattern.bytes[k]) ++k;
        if (k == length) {
            hits.push_back(pos);
            if (hits.size() == maxHits) break;
        }
        if (alignment > last - pos) break;
    }
    return hits;
}

}  // namespace scan
