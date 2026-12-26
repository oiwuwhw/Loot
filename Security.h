#pragma once

#include <cstdint>
#include <optional>

// Debugger / tracing checks. These tell you the process's current state; they do not themselves
// prevent anything. A real feature (ESP, fly, ...) should call IsBeingDebugged() again right before
// doing anything sensitive, since a debugger can attach at any point while the process runs.

namespace security {

inline constexpr uint32_t kCsGetTaskAllow = 0x00000004;  // CS_GET_TASK_ALLOW, from Apple's codesign.h
inline constexpr uint32_t kCsDebugged = 0x10000000;      // CS_DEBUGGED, from Apple's codesign.h

// Raw codesign status flags for this process (see Apple's codesign.h), or nullopt if the csops
// symbol can't be resolved or the call fails. csops is not declared in the public iOS SDK headers,
// so this looks it up by name at runtime.
std::optional<uint32_t> ReadCodesignFlags();

// True if this process is currently traced: either the kernel's P_TRACED flag (sysctl
// KERN_PROC_PID) or csops' CS_DEBUGGED bit is set. Either alone is enough; LLDB attaching after
// launch typically sets P_TRACED without CS_DEBUGGED, while being launched already attached
// (e.g. "Run" from Xcode) sets CS_DEBUGGED too.
bool IsBeingDebugged();

}  // namespace security
