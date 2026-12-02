#pragma once

#include <cstdint>

namespace dsh::platform {

struct GuardedCallFault {
    unsigned long      code = 0;
    unsigned long long instruction = 0;
    unsigned long long address = 0;
    unsigned long long rip = 0;
    unsigned long long rsp = 0;
    unsigned long long rbp = 0;
    unsigned long long rdi = 0;
    unsigned long long rsi = 0;
    unsigned long long rax = 0;
    unsigned long long rbx = 0;
    unsigned long long rcx = 0;
    unsigned long long rdx = 0;
};

[[nodiscard]] GuardedCallFault guarded_call_fault() noexcept;

using GuardedThunk = void (*)(void* context);

[[nodiscard]] bool guarded_call(GuardedThunk thunk, void* context) noexcept;

}
