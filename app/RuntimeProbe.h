#pragma once

#include <string>

namespace RuntimeProbe {

using StatusHandler = void (*)(const std::string&);

void run(const std::wstring& localState, StatusHandler statusHandler);

}
