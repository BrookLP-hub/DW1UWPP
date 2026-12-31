#include "pch.h"
#include "WindowsFileSource.h"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace dw1 {
namespace {

std::runtime_error windowsError(const char* operation) {
    char message[256];
    std::snprintf(message, sizeof(message), "%s failed gle=%lu", operation, GetLastError());
    return std::runtime_error(message);
}

}

std::shared_ptr<WindowsFileSource> WindowsFileSource::open(const std::wstring& path) {
    HANDLE file = ::CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                OPEN_EXISTING, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        throw windowsError("CreateFile2(disc)");
    }
    LARGE_INTEGER size{};
    if (!::GetFileSizeEx(file, &size) || size.QuadPart < 0) {
        const DWORD error = GetLastError();
        ::CloseHandle(file);
        ::SetLastError(error);
        throw windowsError("GetFileSizeEx(disc)");
    }
    return std::shared_ptr<WindowsFileSource>(new WindowsFileSource(
        file, static_cast<uint64_t>(size.QuadPart)));
}

WindowsFileSource::WindowsFileSource(HANDLE file, uint64_t size)
    : file_(file), size_(size) {
}

WindowsFileSource::~WindowsFileSource() {
    ::CloseHandle(file_);
}

uint64_t WindowsFileSource::size() const {
    return size_;
}

bool WindowsFileSource::readAt(uint64_t offset, void* buffer, size_t size, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (offset > size_ || size > size_ - offset ||
        offset > static_cast<uint64_t>(std::numeric_limits<LONGLONG>::max())) {
        error = "Windows disc read is outside the file";
        return false;
    }
    if (size == 0) {
        return true;
    }

    LARGE_INTEGER position{};
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!::SetFilePointerEx(file_, position, nullptr, FILE_BEGIN)) {
        char message[256];
        std::snprintf(message, sizeof(message), "SetFilePointerEx(disc) failed gle=%lu", GetLastError());
        error = message;
        return false;
    }

    auto* out = static_cast<uint8_t*>(buffer);
    size_t remaining = size;
    while (remaining > 0) {
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(remaining, 1024U * 1024U));
        DWORD read = 0;
        if (!::ReadFile(file_, out, chunk, &read, nullptr)) {
            char message[256];
            std::snprintf(message, sizeof(message), "ReadFile(disc) failed gle=%lu", GetLastError());
            error = message;
            return false;
        }
        if (read == 0) {
            error = "ReadFile(disc) returned an unexpected EOF";
            return false;
        }
        out += read;
        remaining -= read;
    }
    return true;
}

}
