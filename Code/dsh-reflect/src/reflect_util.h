#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

#include "dsh/reflect/offsets.h"
#include "dsh/reflect/scanner.h"
#include "dsh/reflect/world.h"

namespace dsh::reflect::detail {

inline std::uint64_t read_u64(std::uintptr_t addr) {
    std::uint64_t v = 0;
    if (!try_read_u64(addr, v)) return 0;
    return v;
}

inline std::string name_of_object(std::uintptr_t obj) {
    const std::uint64_t nameField = read_u64(obj + offsets::kUObjectNameOffset);
    if (nameField == 0) return {};
    std::string out;
    std::string note;
    if (!resolve_fname(static_cast<std::uint32_t>(nameField & 0xFFFFFFFFu), out, note)) return {};
    return out;
}

struct ArrayHeader {
    std::uintptr_t data = 0;
    std::uint32_t  num = 0;
    std::uint32_t  max = 0;
};

inline bool read_tarray(std::uintptr_t addr, std::uint32_t limit, ArrayHeader& out, std::string& note) {
    const std::uint64_t data = read_u64(addr);
    std::uint32_t num = 0;
    std::uint32_t max = 0;
    if (!try_read_u32(addr + 8, num) || !try_read_u32(addr + 12, max)) {
        note = "the array header is not readable";
        return false;
    }
    if (num == 0) {
        out = ArrayHeader{};
        return true;
    }
    if (num > limit) {
        char buf[176];
        std::snprintf(buf, sizeof(buf),
                      "the array's element count %u is above the sane bound %u, so its elements were NOT "
                      "read (the layout is not what this code expects)", num, limit);
        note = buf;
        return false;
    }
    if (max < num || data < 0x10000) {
        char buf[176];
        std::snprintf(buf, sizeof(buf),
                      "the array header is inconsistent (data=0x%llX num=%u max=%u), so its elements were "
                      "NOT read", static_cast<unsigned long long>(data), num, max);
        note = buf;
        return false;
    }
    out.data = static_cast<std::uintptr_t>(data);
    out.num = num;
    out.max = max;
    return true;
}

inline bool read_tarray(std::uintptr_t addr, std::uint32_t limit, ArrayHeader& out) {
    std::string ignored;
    return read_tarray(addr, limit, out, ignored);
}

}
