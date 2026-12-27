#include "MachVM.h"

#include <mach/mach.h>
#include <mach/vm_map.h>
#include <mach/vm_region.h>

// NOTE: mach/mach_vm.h (and the mach_vm_* functions it declares) is excluded from the iOS SDK —
// including it is a hard compile error there ("mach_vm.h unsupported"), confirmed by an actual
// build. This file uses the older vm_* calls instead (vm_region_64, vm_read_overwrite, vm_write,
// vm_protect). On a 64-bit process their vm_address_t/vm_size_t types are themselves 64-bit (a
// different C++ type from mach_vm_address_t/mach_vm_size_t, same width), so they still address the
// full address space; they are not a 32-bit-limited fallback here.

namespace machvm {
namespace {

// One call's worth of basic region info, looked up fresh each time: a region found a moment ago
// can have been resized, unmapped, or had its protection changed by the time we act on it.
bool QueryRegion(vm_address_t address, vm_address_t& outBase, vm_size_t& outSize,
                 vm_region_basic_info_data_64_t& outInfo) {
    mach_msg_type_number_t infoCount = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t objectName = MACH_PORT_NULL;
    outBase = address;
    const kern_return_t result = vm_region_64(mach_task_self(), &outBase, &outSize, VM_REGION_BASIC_INFO_64,
                                              reinterpret_cast<vm_region_info_t>(&outInfo), &infoCount, &objectName);
    return result == KERN_SUCCESS;
}

}  // namespace

std::vector<Region> EnumerateRegions() {
    std::vector<Region> regions;
    vm_address_t address = 0;

    for (;;) {
        vm_address_t base = 0;
        vm_size_t size = 0;
        vm_region_basic_info_data_64_t info{};
        if (!QueryRegion(address, base, size, info)) break;  // KERN_INVALID_ADDRESS past the last region

        Region region;
        region.base = static_cast<uintptr_t>(base);
        region.size = static_cast<size_t>(size);
        region.readable = (info.protection & VM_PROT_READ) != 0;
        region.writable = (info.protection & VM_PROT_WRITE) != 0;
        region.executable = (info.protection & VM_PROT_EXECUTE) != 0;
        regions.push_back(region);

        address = base + size;
    }
    return regions;
}

bool ReadMemory(uintptr_t address, size_t size, std::vector<uint8_t>& out) {
    if (size == 0) {
        out.clear();
        return true;
    }
    out.resize(size);
    vm_size_t readSize = 0;
    const kern_return_t result =
        vm_read_overwrite(mach_task_self(), static_cast<vm_address_t>(address), static_cast<vm_size_t>(size),
                          reinterpret_cast<vm_address_t>(out.data()), &readSize);
    return result == KERN_SUCCESS && readSize == size;
}

bool WriteMemory(uintptr_t address, const std::vector<uint8_t>& data) {
    if (data.empty()) return true;

    vm_address_t regionBase = 0;
    vm_size_t regionSize = 0;
    vm_region_basic_info_data_64_t info{};
    if (!QueryRegion(static_cast<vm_address_t>(address), regionBase, regionSize, info)) return false;
    if (static_cast<uintptr_t>(regionBase) > address) return false;  // address falls before any mapped region

    const task_t task = mach_task_self();
    const bool needsProtect = (info.protection & VM_PROT_WRITE) == 0;
    if (needsProtect) {
        if (vm_protect(task, regionBase, regionSize, FALSE, info.protection | VM_PROT_WRITE) != KERN_SUCCESS) {
            return false;
        }
    }
    const kern_return_t result = vm_write(task, static_cast<vm_address_t>(address), reinterpret_cast<vm_offset_t>(data.data()),
                                          static_cast<mach_msg_type_number_t>(data.size()));
    if (needsProtect) {
        vm_protect(task, regionBase, regionSize, FALSE, info.protection);  // best-effort restore
    }
    return result == KERN_SUCCESS;
}

}  // namespace machvm
