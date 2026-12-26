#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

// Everything that depends on one specific Minecraft build lives in this file.
// std::nullopt means "not measured yet" and is never the same thing as 0.
//
// Address convention for every offset added here: RVA = address inside the main executable
// minus the base of its __TEXT segment (the image base that IDA or Ghidra shows).

namespace cfg {

// Identity of the build the values below were measured on.
// Fill these from the report the dylib writes on first launch.
inline constexpr std::optional<std::string_view> kExpectedUuid = std::nullopt;       // LC_UUID of the executable
inline constexpr std::optional<uint64_t> kExpectedCodeSize = std::nullopt;           // size of __TEXT,__text in bytes
inline constexpr std::optional<std::string_view> kMeasuredOnVersion = std::nullopt;  // Minecraft version, typed by hand

struct Signature {
    std::string_view name;
    std::string_view pattern;  // hex bytes, "??" is a wildcard, e.g. "FD 7B ?? A9"
};

// No signatures have been measured yet.
inline constexpr std::array<Signature, 0> kSignatures{};

}  // namespace cfg
