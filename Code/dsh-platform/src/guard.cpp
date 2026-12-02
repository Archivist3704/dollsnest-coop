#include "dsh/platform/guard.h"

#include <windows.h>

namespace dsh::platform {
namespace {

GuardedCallFault g_fault{};

int __cdecl capture_fault(EXCEPTION_POINTERS* info) {
    if (info != nullptr && info->ExceptionRecord != nullptr) {
        g_fault.code = info->ExceptionRecord->ExceptionCode;
        g_fault.instruction = reinterpret_cast<unsigned long long>(info->ExceptionRecord->ExceptionAddress);
        g_fault.address = info->ExceptionRecord->NumberParameters >= 2
                              ? static_cast<unsigned long long>(info->ExceptionRecord->ExceptionInformation[1])
                              : 0ull;
    }
    if (info != nullptr && info->ContextRecord != nullptr) {
        const CONTEXT* context = info->ContextRecord;
        g_fault.rip = static_cast<unsigned long long>(context->Rip);
        g_fault.rsp = static_cast<unsigned long long>(context->Rsp);
        g_fault.rbp = static_cast<unsigned long long>(context->Rbp);
        g_fault.rdi = static_cast<unsigned long long>(context->Rdi);
        g_fault.rsi = static_cast<unsigned long long>(context->Rsi);
        g_fault.rax = static_cast<unsigned long long>(context->Rax);
        g_fault.rbx = static_cast<unsigned long long>(context->Rbx);
        g_fault.rcx = static_cast<unsigned long long>(context->Rcx);
        g_fault.rdx = static_cast<unsigned long long>(context->Rdx);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

}

GuardedCallFault guarded_call_fault() noexcept { return g_fault; }

bool guarded_call(GuardedThunk thunk, void* context) noexcept {
    g_fault = GuardedCallFault{};
    __try {
        thunk(context);
    } __except (capture_fault(GetExceptionInformation())) {
        return false;
    }
    return true;
}

}
