#pragma once

// Compile-time XOR string obfuscation. A literal wrapped in OBF("text") is stored in the dylib as
// ciphertext and only turned into a std::string at the point it is used, so a static "strings" scan
// or a quick look in Hopper/IDA does not show it directly. It does NOT stop someone stepping through
// the decode call itself with a debugger; that is what security.h's debugger check is for.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace obf {

template <size_t N>
struct Buffer {
    std::array<uint8_t, N> bytes{};
    uint8_t key = 0;
};

template <size_t N>
constexpr Buffer<N> Encode(const char (&text)[N], uint8_t key) {
    Buffer<N> result;
    result.key = key;
    for (size_t i = 0; i < N; ++i) {
        result.bytes[i] = static_cast<uint8_t>(static_cast<uint8_t>(text[i]) ^ static_cast<uint8_t>(key + i));
    }
    return result;
}

template <size_t N>
std::string Decode(const Buffer<N>& buffer) {
    std::string result;
    result.resize(N - 1);  // drop the trailing NUL that Encode copied in
    for (size_t i = 0; i < N - 1; ++i) {
        result[i] = static_cast<char>(buffer.bytes[i] ^ static_cast<uint8_t>(buffer.key + i));
    }
    return result;
}

}  // namespace obf

// `static constexpr` forces the XOR pass to happen at compile time, so only ciphertext bytes land
// in the binary; __COUNTER__ gives each call site its own key so two identical literals don't produce
// identical ciphertext. Safe to call repeatedly (e.g. in a loop); each call redoes the cheap decode.
#define OBF(text)                                                                        \
    ([]() -> std::string {                                                               \
        static constexpr auto bt_obf_buf = ::obf::Encode(text, static_cast<uint8_t>(__COUNTER__ * 41u + 7u)); \
        return ::obf::Decode(bt_obf_buf);                                                \
    }())
