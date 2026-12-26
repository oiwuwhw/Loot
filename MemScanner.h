#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

// Pure value-scan logic, independent of any OS call, so it can be checked without the game. The
// production path (UI.mm) feeds it buffers read by machvm::ReadMemory; tests feed it buffers built
// by hand.
//
// Workflow (the classic Cheat-Engine-style "value scan, move, scan again" technique, run from
// inside the process since there is no external scanner available on a non-jailbroken device):
// read the game's own coordinate display, call FindVec3 once to get an initial candidate list,
// move in-game and read the new coordinates, then call Narrow to keep only the candidates whose
// value changed to match. Two or three rounds usually narrow a real position field down to one or
// a handful of addresses.

namespace memscan {

struct Snapshot {
    uintptr_t base = 0;
    std::vector<uint8_t> bytes;  // contents of [base, base + bytes.size())
};

// Every offset in `snapshot.bytes`, 4-byte aligned, where 3 consecutive little-endian floats are
// each within `epsilon` of x, y, z. Returned as absolute addresses (snapshot.base + offset),
// ascending. A non-finite reading at a given offset can never match (real positions are finite).
std::vector<uintptr_t> FindVec3(const Snapshot& snapshot, float x, float y, float z, float epsilon);

// Same, run over several snapshots (e.g. one per memory region) in one pass; results keep each
// snapshot's own relative order but are not sorted across snapshots.
std::vector<uintptr_t> FindVec3(const std::vector<Snapshot>& snapshots, float x, float y, float z, float epsilon);

// `read` fills `outTwelveBytes` with the 12 bytes currently at `address` and returns true, or
// returns false if that is not currently possible (region unmapped, etc). Keeps only the addresses
// in `candidates` whose current value still matches x, y, z within `epsilon`.
using ReadFn = std::function<bool(uintptr_t address, std::array<uint8_t, 12>& outTwelveBytes)>;
std::vector<uintptr_t> Narrow(const std::vector<uintptr_t>& candidates, float x, float y, float z, float epsilon,
                              const ReadFn& read);

}  // namespace memscan
