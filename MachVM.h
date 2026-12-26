#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Thin wrapper around the Mach VM calls, used to read and write THIS process's own memory
// (mach_task_self()). A task reading or writing itself needs no special entitlement; that
// requirement only applies to attaching to a DIFFERENT process (task_for_pid), which this dylib,
// running inside the game's own process, has no need for.

namespace machvm {

struct Region {
    uintptr_t base = 0;
    size_t size = 0;
    bool readable = false;
    bool writable = false;
    bool executable = false;
};

// Every currently mapped region of this process, ascending by address. Includes the main
// executable, loaded frameworks, the heap, thread stacks and anonymous mappings alike; callers
// that only want scannable game data should filter by `readable` (and usually `writable`, since
// player-owned state lives in writable memory, not in a loaded framework's own code or constants).
std::vector<Region> EnumerateRegions();

// Reads `size` bytes starting at `address` into `out` (resized to `size` on success). False, with
// `out` left unspecified, if any part of the range is unmapped, unreadable, or the read fails for
// any other reason (for instance the region was unmapped between EnumerateRegions() and this call).
bool ReadMemory(uintptr_t address, size_t size, std::vector<uint8_t>& out);

// Writes `data` to `address`. If the containing region is not currently writable, this first tries
// mach_vm_protect to add write permission (restoring the original permission afterwards), the same
// thing a debugger does to patch a constant data page. False if the region can't be found, can't be
// made writable, or the write itself fails.
bool WriteMemory(uintptr_t address, const std::vector<uint8_t>& data);

}  // namespace machvm
