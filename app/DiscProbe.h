#pragma once

#include <cstdint>
#include <string>

namespace DiscProbe {

struct Result {
    bool ok = false;
    uint64_t bytes = 0;
    uint32_t sectors = 0;
    uint32_t crc32 = 0;
    std::string sha1;
    std::string boot;
    std::string error;
};

Result verify(const std::wstring& localState);

}
