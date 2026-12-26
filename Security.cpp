#include "Security.h"

#include <dlfcn.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

namespace security {
namespace {

bool IsTracedBySysctl() {
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()};
    struct kinfo_proc info {};
    size_t size = sizeof(info);
    if (sysctl(mib, 4, &info, &size, nullptr, 0) != 0) return false;
    return (info.kp_proc.p_flag & P_TRACED) != 0;
}

}  // namespace

std::optional<uint32_t> ReadCodesignFlags() {
    using CsopsFunction = int (*)(pid_t, unsigned int, void*, size_t);
    const auto csops = reinterpret_cast<CsopsFunction>(dlsym(RTLD_DEFAULT, "csops"));
    if (!csops) return std::nullopt;
    uint32_t flags = 0;
    if (csops(getpid(), 0 /* CS_OPS_STATUS */, &flags, sizeof flags) != 0) return std::nullopt;
    return flags;
}

bool IsBeingDebugged() {
    if (IsTracedBySysctl()) return true;
    if (const auto flags = ReadCodesignFlags()) return (*flags & kCsDebugged) != 0;
    return false;
}

}  // namespace security
