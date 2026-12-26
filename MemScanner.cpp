#include "MemScanner.h"

#include <cmath>
#include <cstring>

namespace memscan {
namespace {

bool CloseEnough(const uint8_t* bytes, float x, float y, float z, float epsilon) {
    float values[3];
    std::memcpy(values, bytes, sizeof values);
    const float target[3] = {x, y, z};
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(values[i])) return false;
        if (std::fabs(values[i] - target[i]) > epsilon) return false;
    }
    return true;
}

}  // namespace

std::vector<uintptr_t> FindVec3(const Snapshot& snapshot, float x, float y, float z, float epsilon) {
    std::vector<uintptr_t> hits;
    const auto& bytes = snapshot.bytes;
    if (bytes.size() < 12) return hits;
    for (size_t offset = 0; offset + 12 <= bytes.size(); offset += 4) {
        if (CloseEnough(bytes.data() + offset, x, y, z, epsilon)) {
            hits.push_back(snapshot.base + offset);
        }
    }
    return hits;
}

std::vector<uintptr_t> FindVec3(const std::vector<Snapshot>& snapshots, float x, float y, float z, float epsilon) {
    std::vector<uintptr_t> hits;
    for (const auto& snapshot : snapshots) {
        auto found = FindVec3(snapshot, x, y, z, epsilon);
        hits.insert(hits.end(), found.begin(), found.end());
    }
    return hits;
}

std::vector<uintptr_t> Narrow(const std::vector<uintptr_t>& candidates, float x, float y, float z, float epsilon,
                              const ReadFn& read) {
    std::vector<uintptr_t> survivors;
    std::array<uint8_t, 12> buffer{};
    for (uintptr_t address : candidates) {
        if (read(address, buffer) && CloseEnough(buffer.data(), x, y, z, epsilon)) {
            survivors.push_back(address);
        }
    }
    return survivors;
}

}  // namespace memscan
