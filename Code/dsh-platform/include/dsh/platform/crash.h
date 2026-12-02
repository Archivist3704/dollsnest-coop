#pragma once

namespace dsh::platform {

void install_crash_handler(const char* buildId);

void ensure_crash_handler();

[[nodiscard]] bool crash_handler_installed();

}
