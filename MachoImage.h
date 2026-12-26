#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace macho {

struct ImageInfo {
    std::string path;
    std::string uuid;                 // lowercase, dashed; empty when the image has no LC_UUID
    intptr_t slide = 0;
    uint32_t cpuType = 0;
    uint32_t cpuSubType = 0;
    uintptr_t textBase = 0;           // runtime address of the __TEXT segment (the image base)
    uint64_t textSize = 0;
    uintptr_t codeBase = 0;           // runtime address of the __TEXT,__text section
    uint64_t codeSize = 0;
    std::optional<uint32_t> cryptId;  // empty when the image has no LC_ENCRYPTION_INFO_64; nonzero = still encrypted
};

// First loaded image of type MH_EXECUTE whose load commands parse and describe a consistent __TEXT,__text.
std::optional<ImageInfo> FindMainExecutable();

}  // namespace macho
