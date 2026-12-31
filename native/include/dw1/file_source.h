#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace dw1 {

class FileSource {
public:
    virtual ~FileSource() = default;

    virtual uint64_t size() const = 0;
    virtual bool readAt(uint64_t offset, void* buffer, size_t size, std::string& error) = 0;
};

}
