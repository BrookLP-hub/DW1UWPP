#pragma once

#include <string>

namespace Log {

void init();
void line(const char* fmt, ...);
void hex(const char* what, unsigned long value);

}

#define LOG(...) Log::line(__VA_ARGS__)
#define LOGERR(what) Log::line("%s FAILED gle=%lu line=%d", (what), GetLastError(), __LINE__)
