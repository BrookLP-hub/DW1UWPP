#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace dw1 {

class Crc32 {
public:
    Crc32();

    void update(const void* data, size_t size);
    uint32_t final() const;

private:
    uint32_t value_;
};

class Sha1 {
public:
    Sha1();

    void update(const void* data, size_t size);
    std::array<uint8_t, 20> final();
    std::string finalHex();

private:
    void transform(const uint8_t* block);

    std::array<uint32_t, 5> state_;
    std::array<uint8_t, 64> block_{};
    size_t blockSize_;
    uint64_t totalBytes_;
};

std::string hex32(uint32_t value);

}
