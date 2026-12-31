#pragma once

#include <dw1/file_source.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace dw1 {

inline constexpr size_t kRawSectorSize = 2352;
inline constexpr size_t kSectorDataSize = 2048;
inline constexpr size_t kSectorDataOffset = 24;
inline constexpr size_t kSubmodeOffset = 18;
inline constexpr uint8_t kSubmodeForm2 = 0x20;
inline constexpr uint64_t kExpectedDiscBytes = 381771936ULL;
inline constexpr uint32_t kExpectedDiscCrc32 = 0xE6FDD00EU;
inline constexpr const char* kExpectedDiscSha1 = "5611645da66183e30d11fb6c11a2784ff47e1fdb";
inline constexpr const char* kExpectedBootName = "SLUS_010.32";

class DiscError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct FileEntry {
    uint32_t lba;
    uint32_t size;
    bool isDirectory;
    std::string name;
};

struct CueSheet {
    std::string binaryPath;
};

struct DiscIdentity {
    uint64_t bytes;
    uint32_t sectors;
    uint32_t crc32;
    std::string sha1;

    bool matchesExpected() const;
};

class Disc {
public:
    explicit Disc(std::shared_ptr<FileSource> source);

    uint32_t sectorCount() const;
    std::array<uint8_t, kRawSectorSize> readRaw(uint32_t lba) const;
    std::array<uint8_t, kSectorDataSize> readData(uint32_t lba) const;
    bool isForm2(uint32_t lba) const;
    DiscIdentity verifyIdentity() const;

    std::optional<FileEntry> find(const std::string& path) const;
    std::optional<std::vector<uint8_t>> readFile(
        const std::string& path, size_t maxBytes = 64ULL * 1024ULL * 1024ULL) const;
    std::string bootName() const;

private:
    struct Record {
        FileEntry entry;
        bool special;
    };

    std::vector<Record> readDirectory(const FileEntry& directory) const;
    std::vector<uint8_t> readExtent(uint32_t lba, uint32_t size, size_t maxBytes) const;
    Record rootRecord() const;

    std::shared_ptr<FileSource> source_;
    uint64_t bytes_;
    uint32_t sectors_;
};

CueSheet parseCue(const std::string& text);
std::string parseBootName(const std::string& systemCnf);

}
