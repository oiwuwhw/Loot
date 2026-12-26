#include "MachoImage.h"

#include <mach-o/dyld.h>
#include <mach-o/loader.h>

#include <cstdio>
#include <cstring>

namespace macho {
namespace {

std::string FormatUuid(const uint8_t (&u)[16]) {
    char text[37];
    std::snprintf(text, sizeof text,
                  "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7],
                  u[8], u[9], u[10], u[11], u[12], u[13], u[14], u[15]);
    return text;
}

bool NameIs(const char (&field)[16], const char* expected) {
    return std::strncmp(field, expected, sizeof field) == 0;
}

uintptr_t Rebase(uint64_t address, intptr_t slide) {
    return static_cast<uintptr_t>(address) + static_cast<uintptr_t>(slide);
}

std::optional<ImageInfo> Parse(const mach_header* header, intptr_t slide, const char* path) {
    if (!header || header->magic != MH_MAGIC_64) return std::nullopt;
    const auto* header64 = reinterpret_cast<const mach_header_64*>(header);
    if (header64->filetype != MH_EXECUTE) return std::nullopt;

    ImageInfo info;
    info.path = path ? path : "";
    info.slide = slide;
    info.cpuType = static_cast<uint32_t>(header64->cputype);
    info.cpuSubType = static_cast<uint32_t>(header64->cpusubtype) & ~static_cast<uint32_t>(CPU_SUBTYPE_MASK);

    bool haveText = false;
    bool haveCode = false;
    const uint8_t* cursor = reinterpret_cast<const uint8_t*>(header64 + 1);
    const uint8_t* const end = cursor + header64->sizeofcmds;

    for (uint32_t i = 0; i < header64->ncmds; ++i) {
        const size_t remaining = static_cast<size_t>(end - cursor);
        if (remaining < sizeof(load_command)) return std::nullopt;
        const auto* command = reinterpret_cast<const load_command*>(cursor);
        if (command->cmdsize < sizeof(load_command) || command->cmdsize > remaining) return std::nullopt;

        switch (command->cmd) {
            case LC_SEGMENT_64: {
                if (command->cmdsize < sizeof(segment_command_64)) return std::nullopt;
                const auto* segment = reinterpret_cast<const segment_command_64*>(command);
                if (!NameIs(segment->segname, SEG_TEXT)) break;

                const uint64_t sectionBytes = static_cast<uint64_t>(segment->nsects) * sizeof(section_64);
                if (sectionBytes > command->cmdsize - sizeof(segment_command_64)) return std::nullopt;

                info.textBase = Rebase(segment->vmaddr, slide);
                info.textSize = segment->vmsize;
                haveText = true;

                const auto* sections = reinterpret_cast<const section_64*>(segment + 1);
                for (uint32_t s = 0; s < segment->nsects; ++s) {
                    if (NameIs(sections[s].segname, SEG_TEXT) && NameIs(sections[s].sectname, SECT_TEXT)) {
                        info.codeBase = Rebase(sections[s].addr, slide);
                        info.codeSize = sections[s].size;
                        haveCode = true;
                    }
                }
                break;
            }
            case LC_UUID: {
                if (command->cmdsize < sizeof(uuid_command)) return std::nullopt;
                info.uuid = FormatUuid(reinterpret_cast<const uuid_command*>(command)->uuid);
                break;
            }
            case LC_ENCRYPTION_INFO_64: {
                if (command->cmdsize < sizeof(encryption_info_command_64)) return std::nullopt;
                info.cryptId = reinterpret_cast<const encryption_info_command_64*>(command)->cryptid;
                break;
            }
            default:
                break;
        }
        cursor += command->cmdsize;
    }

    if (!haveText || !haveCode || info.textSize == 0 || info.codeSize == 0) return std::nullopt;
    if (info.codeBase < info.textBase) return std::nullopt;
    const uint64_t codeOffset = info.codeBase - info.textBase;
    if (codeOffset > info.textSize || info.codeSize > info.textSize - codeOffset) return std::nullopt;
    return info;
}

}  // namespace

std::optional<ImageInfo> FindMainExecutable() {
    const uint32_t count = _dyld_image_count();
    for (uint32_t i = 0; i < count; ++i) {
        if (auto info = Parse(_dyld_get_image_header(i), _dyld_get_image_vmaddr_slide(i), _dyld_get_image_name(i))) {
            return info;
        }
    }
    return std::nullopt;
}

}  // namespace macho
