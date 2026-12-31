#pragma once

#include <string>

namespace GraphicsProbe {
struct Result;
}

namespace RuntimeProbe {

using StatusHandler = void (*)(const std::string&);

void run(const std::wstring& localState, const GraphicsProbe::Result& graphics,
         StatusHandler statusHandler);

}
