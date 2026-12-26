// Entry point of the injected dylib. It identifies the game build, reports what it found, and installs
// the on-screen menu. It does not read or modify any game memory.

#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>

#include <os/log.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "Config.h"
#include "MachoImage.h"
#include "Obfuscate.h"
#include "PatternScan.h"
#include "Security.h"
#include "UI.h"

namespace {

constexpr size_t kMaxClassNamesInReport = 150;

enum class BuildStatus { Unmeasured, Match, Mismatch };

BuildStatus CheckBuild(const macho::ImageInfo& image) {
    if (!cfg::kExpectedUuid && !cfg::kExpectedCodeSize) return BuildStatus::Unmeasured;
    if (cfg::kExpectedUuid && *cfg::kExpectedUuid != image.uuid) return BuildStatus::Mismatch;
    if (cfg::kExpectedCodeSize && *cfg::kExpectedCodeSize != image.codeSize) return BuildStatus::Mismatch;
    return BuildStatus::Match;
}

const char* StatusText(BuildStatus status) {
    switch (status) {
        case BuildStatus::Unmeasured: return "unmeasured (kExpectedUuid / kExpectedCodeSize are not set in Config.h)";
        case BuildStatus::Match: return "match";
        case BuildStatus::Mismatch: return "MISMATCH (this is not the build the config was measured on)";
    }
    return "unknown";
}

void AppendDebugStatus(NSMutableString* report) {
    const auto flags = security::ReadCodesignFlags();
    if (flags) {
        [report appendFormat:@"codesign status flags: 0x%x%s%s\n", *flags,
                             (*flags & security::kCsGetTaskAllow) ? " GET_TASK_ALLOW" : "",
                             (*flags & security::kCsDebugged) ? " DEBUGGED" : ""];
    } else {
        [report appendString:@"codesign status flags: unavailable\n"];
    }
    [report appendFormat:@"being traced right now: %s\n", security::IsBeingDebugged() ? "YES" : "no"];
}

void AppendObjcClasses(NSMutableString* report, const std::string& imagePath) {
    unsigned int count = 0;
    const char** names = objc_copyClassNamesForImage(imagePath.c_str(), &count);
    std::vector<std::string> sorted;
    for (unsigned int i = 0; names && i < count; ++i) sorted.emplace_back(names[i]);
    std::free(names);
    std::sort(sorted.begin(), sorted.end());

    [report appendFormat:@"objc classes in main image: %u (first %zu, sorted)\n", count,
                         std::min(sorted.size(), kMaxClassNamesInReport)];
    for (size_t i = 0; i < sorted.size() && i < kMaxClassNamesInReport; ++i) {
        [report appendFormat:@"  %s\n", sorted[i].c_str()];
    }
}

void AppendSignature(NSMutableString* report, const macho::ImageInfo& image, const cfg::Signature& signature) {
    const std::string name(signature.name);
    const auto pattern = scan::ParsePattern(signature.pattern);
    if (!pattern) {
        [report appendFormat:@"signature %s: pattern is invalid\n", name.c_str()];
        return;
    }
    const auto* code = reinterpret_cast<const uint8_t*>(image.codeBase);
    const auto hits = scan::FindAll(code, static_cast<size_t>(image.codeSize), *pattern, 2, 4);
    if (hits.empty()) {
        [report appendFormat:@"signature %s: no match\n", name.c_str()];
    } else if (hits.size() > 1) {
        [report appendFormat:@"signature %s: ambiguous, 2 or more matches\n", name.c_str()];
    } else {
        const unsigned long long rva = image.codeBase + hits.front() - image.textBase;
        [report appendFormat:@"signature %s: unique match, RVA 0x%llx\n", name.c_str(), rva];
    }
}

void Publish(NSString* report, bool copyToClipboard) {
    os_log(OS_LOG_DEFAULT, "%{public}@", report);

    NSArray<NSString*>* directories = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
    if (directories.count > 0) {
        NSString* path = [directories[0] stringByAppendingPathComponent:[NSString stringWithUTF8String:OBF("BedrockTool.log").c_str()]];
        NSError* error = nil;
        if (![report writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:&error]) {
            os_log_error(OS_LOG_DEFAULT, "%{public}s: could not write %{public}@: %{public}@", OBF("BedrockTool").c_str(), path, error);
        }
    }
    if (copyToClipboard) {
        [UIPasteboard generalPasteboard].string = report;
    }
}

void Run() {
    NSMutableString* report = [NSMutableString stringWithUTF8String:OBF("BedrockTool report\n").c_str()];

    const auto image = macho::FindMainExecutable();
    if (!image) {
        [report appendString:@"main executable: NOT FOUND (no MH_EXECUTE image with a consistent __TEXT,__text)\n"];
        AppendDebugStatus(report);
        Publish(report, true);
        ui::Start("main executable not found, see the report in the clipboard");
        return;
    }

    const BuildStatus status = CheckBuild(*image);
    [report appendFormat:@"executable: %s\n", image->path.c_str()];
    [report appendFormat:@"uuid: %s\n", image->uuid.empty() ? "(none)" : image->uuid.c_str()];
    [report appendFormat:@"cpu: type 0x%x subtype 0x%x\n", image->cpuType, image->cpuSubType];
    [report appendFormat:@"slide: 0x%llx\n", (unsigned long long)image->slide];
    [report appendFormat:@"__TEXT: base 0x%llx size 0x%llx\n", (unsigned long long)image->textBase, (unsigned long long)image->textSize];
    [report appendFormat:@"__text: base 0x%llx size 0x%llx (decimal %llu)\n", (unsigned long long)image->codeBase,
                         (unsigned long long)image->codeSize, (unsigned long long)image->codeSize];
    if (image->cryptId) {
        [report appendFormat:@"cryptid: %u%s\n", *image->cryptId, *image->cryptId ? " (STILL ENCRYPTED, the IPA must be decrypted)" : ""];
    } else {
        [report appendString:@"cryptid: no LC_ENCRYPTION_INFO_64 present\n"];
    }
    [report appendFormat:@"build check: %s\n", StatusText(status)];
    AppendDebugStatus(report);

    if (status == BuildStatus::Match) {
        [report appendFormat:@"signatures configured: %zu\n", cfg::kSignatures.size()];
        for (const auto& signature : cfg::kSignatures) AppendSignature(report, *image, signature);
    } else {
        [report appendString:@"signatures: skipped, build not confirmed\n"];
    }
    AppendObjcClasses(report, image->path);

    Publish(report, status != BuildStatus::Match);
    ui::Start(std::string("Build check: ") + StatusText(status));
}

}  // namespace

__attribute__((constructor)) static void BedrockToolEntry(void) {
    dispatch_async(dispatch_get_main_queue(), ^{
        Run();
    });
}
