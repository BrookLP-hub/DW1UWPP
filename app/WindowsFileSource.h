#pragma once

#include <dw1/file_source.h>

#include <windows.h>

#include <memory>
#include <mutex>
#include <string>

namespace dw1 {

class WindowsFileSource final : public FileSource {
public:
    static std::shared_ptr<WindowsFileSource> open(const std::wstring& path);
    ~WindowsFileSource() override;

    WindowsFileSource(const WindowsFileSource&) = delete;
    WindowsFileSource& operator=(const WindowsFileSource&) = delete;

    uint64_t size() const override;
    bool readAt(uint64_t offset, void* buffer, size_t size, std::string& error) override;

private:
    WindowsFileSource(HANDLE file, uint64_t size);

    HANDLE file_;
    uint64_t size_;
    std::mutex mutex_;
};

}
