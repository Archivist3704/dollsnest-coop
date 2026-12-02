#include "dsh/platform/crash.h"

#include "dsh/platform/log.h"

#include <windows.h>

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace dsh::platform {
namespace {

constexpr std::size_t kReportMax = 16384;
constexpr std::size_t kFrameMax  = 24;

LPTOP_LEVEL_EXCEPTION_FILTER g_previous  = nullptr;
bool                         g_installed = false;
char                         g_reportPath[MAX_PATH * 2] = {};
char                         g_buildId[64] = {};

struct ModuleAt {
    char           name[MAX_PATH] = {};
    std::uintptr_t offset         = 0;
    bool           found          = false;
};

ModuleAt module_at(std::uintptr_t address) {
    ModuleAt out;
    if (address == 0) return out;
    HMODULE module = nullptr;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(address), &module) ||
        module == nullptr) {
        return out;
    }
    char full[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameA(module, full, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return out;
    const char* base = full;
    for (const char* p = full; *p; ++p) {
        if (*p == '\\' || *p == '/') base = p + 1;
    }
    std::snprintf(out.name, sizeof(out.name), "%s", base);
    out.offset = address - reinterpret_cast<std::uintptr_t>(module);
    out.found  = true;
    return out;
}

char* append(char* at, char* end, const char* fmt, ...) {
    if (at >= end) return end;
    va_list args;
    va_start(args, fmt);
    const int wanted = std::vsnprintf(at, static_cast<std::size_t>(end - at), fmt, args);
    va_end(args);
    if (wanted < 0) return end;
    const std::size_t room = static_cast<std::size_t>(end - at);
    if (static_cast<std::size_t>(wanted) >= room) return end;
    return at + wanted;
}

void write_report(const char* text, std::size_t length) {
    if (length == 0) return;
    HANDLE file = CreateFileA(g_reportPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(length), &written, nullptr);
    CloseHandle(file);
}

LONG CALLBACK crash_filter(EXCEPTION_POINTERS* info) {
    static char report[kReportMax];
    char* at  = report;
    char* end = report + sizeof(report);

    const EXCEPTION_RECORD* record = info != nullptr ? info->ExceptionRecord : nullptr;
    const std::uintptr_t address =
        record != nullptr ? reinterpret_cast<std::uintptr_t>(record->ExceptionAddress) : 0;

    at = append(at, end, "\n=== dollsnest-coop CRASH ===\n");
    at = append(at, end, "build      : %s\n", g_buildId[0] != 0 ? g_buildId : "unknown");
    at = append(at, end, "thread     : %lu\n", static_cast<unsigned long>(GetCurrentThreadId()));

    if (record != nullptr) {
        at = append(at, end, "exception  : 0x%08lX\n",
                    static_cast<unsigned long>(record->ExceptionCode));
        if (record->ExceptionCode == 0xC0000005u && record->NumberParameters >= 2) {
            const char* kind = record->ExceptionInformation[0] == 0   ? "READ"
                               : record->ExceptionInformation[0] == 1 ? "WRITE"
                               : record->ExceptionInformation[0] == 8 ? "EXECUTE"
                                                                       : "?";
            at = append(at, end, "access     : %s at 0x%llX\n", kind,
                        static_cast<unsigned long long>(record->ExceptionInformation[1]));
        }
        at = append(at, end, "parameters : %lu\n",
                    static_cast<unsigned long>(record->NumberParameters));
    } else {
        at = append(at, end, "exception  : no exception record was handed over\n");
    }

    {
        const ModuleAt where = module_at(address);
        if (where.found) {
            at = append(at, end, "faulting   : 0x%llX %s+0x%llX\n",
                        static_cast<unsigned long long>(address), where.name,
                        static_cast<unsigned long long>(where.offset));
        } else {
            at = append(at, end, "faulting   : 0x%llX (no module owns this address)\n",
                        static_cast<unsigned long long>(address));
        }
    }

    {
        void* frames[kFrameMax] = {};
        const USHORT depth =
            RtlCaptureStackBackTrace(0, static_cast<DWORD>(kFrameMax), frames, nullptr);
        at = append(at, end, "stack      : %u frame(s)\n", static_cast<unsigned>(depth));
        for (USHORT i = 0; i < depth; ++i) {
            const auto frame = reinterpret_cast<std::uintptr_t>(frames[i]);
            const ModuleAt where = module_at(frame);
            if (where.found) {
                at = append(at, end, "  [%02u] 0x%llX %s+0x%llX\n", static_cast<unsigned>(i),
                            static_cast<unsigned long long>(frame), where.name,
                            static_cast<unsigned long long>(where.offset));
            } else {
                at = append(at, end, "  [%02u] 0x%llX\n", static_cast<unsigned>(i),
                            static_cast<unsigned long long>(frame));
            }
        }
    }

    {
        static char crumbs[8192];
        const std::size_t used = log_copy_breadcrumbs(crumbs, sizeof(crumbs));
        at = append(at, end, "breadcrumbs: %zu byte(s)\n", used);
        if (used > 0) at = append(at, end, "%s", crumbs);
    }

    at = append(at, end, "=== end ===\n");
    write_report(report, static_cast<std::size_t>(at - report));

    if (g_previous != nullptr) return g_previous(info);
    return EXCEPTION_EXECUTE_HANDLER;
}

}

void install_crash_handler(const char* buildId) {
    if (g_installed) return;
    g_installed = true;
    std::snprintf(g_buildId, sizeof(g_buildId), "%s", buildId != nullptr ? buildId : "unknown");

    const std::string_view logPath = log_path();
    if (!logPath.empty()) {
        std::snprintf(g_reportPath, sizeof(g_reportPath), "%.*s.crash.txt",
                      static_cast<int>(logPath.size()), logPath.data());
    } else {
        std::snprintf(g_reportPath, sizeof(g_reportPath), "dollsnest-coop.crash.txt");
    }

    g_previous = SetUnhandledExceptionFilter(&crash_filter);
}

bool crash_handler_installed() { return g_installed; }

void ensure_crash_handler() {
    if (!g_installed) return;
    if (SetUnhandledExceptionFilter(&crash_filter) == &crash_filter) return;
    DSH_WARN("crash handler: something else had taken the top-level exception filter (the engine "
             "installs its own after this DLL loads), so it was put back -- the next fatal fault "
             "writes %s", g_reportPath);
}

}
