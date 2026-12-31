#include <dw1/disc.h>

#include <dw1/hash.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <limits>
#include <sstream>
#include <utility>

namespace dw1 {
namespace {

struct ParsedRecord {
    FileEntry entry;
    bool special;
};

std::string trim(const std::string& value) {
    size_t first = 0;
    while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first])) != 0) {
        ++first;
    }
    size_t last = value.size();
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1])) != 0) {
        --last;
    }
    return value.substr(first, last - first);
}

std::string asciiUpper(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return value;
}

std::string asciiLower(std::string value) {
    for (char& c : value) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return value;
}

bool equalsIgnoreCase(const std::string& left, const std::string& right) {
    return asciiLower(left) == asciiLower(right);
}

std::vector<std::string> splitPath(const std::string& path) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= path.size()) {
        const size_t end = path.find_first_of("\\/", start);
        const size_t length = end == std::string::npos ? std::string::npos : end - start;
        const std::string part = path.substr(start, length);
        if (!part.empty()) {
            parts.push_back(part);
        }
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return parts;
}

std::string stripVersion(const std::string& name) {
    std::string out = name.substr(0, name.find(';'));
    if (!out.empty() && out.back() == '.') {
        out.pop_back();
    }
    return out;
}

bool safeRelativePath(const std::string& path) {
    if (path.empty() || path.front() == '/' || path.front() == '\\' ||
        (path.size() > 1 && path[1] == ':')) {
        return false;
    }
    for (const std::string& part : splitPath(path)) {
        if (part == "..") {
            return false;
        }
    }
    return true;
}

uint16_t loadLe16(const uint8_t* bytes) {
    return static_cast<uint16_t>(bytes[0]) |
           static_cast<uint16_t>(static_cast<uint16_t>(bytes[1]) << 8);
}

uint16_t loadBe16(const uint8_t* bytes) {
    return static_cast<uint16_t>(static_cast<uint16_t>(bytes[0]) << 8) |
           static_cast<uint16_t>(bytes[1]);
}

uint32_t loadLe32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) |
           (static_cast<uint32_t>(bytes[1]) << 8) |
           (static_cast<uint32_t>(bytes[2]) << 16) |
           (static_cast<uint32_t>(bytes[3]) << 24);
}

uint32_t loadBe32(const uint8_t* bytes) {
    return (static_cast<uint32_t>(bytes[0]) << 24) |
           (static_cast<uint32_t>(bytes[1]) << 16) |
           (static_cast<uint32_t>(bytes[2]) << 8) |
           static_cast<uint32_t>(bytes[3]);
}

uint32_t loadBoth32(const uint8_t* little, const uint8_t* big) {
    const uint32_t a = loadLe32(little);
    const uint32_t b = loadBe32(big);
    if (a != b) {
        throw DiscError("ISO9660 both-endian field mismatch");
    }
    return a;
}

uint16_t loadBoth16(const uint8_t* little, const uint8_t* big) {
    const uint16_t a = loadLe16(little);
    const uint16_t b = loadBe16(big);
    if (a != b) {
        throw DiscError("ISO9660 both-endian field mismatch");
    }
    return a;
}

ParsedRecord parseRecord(const uint8_t* bytes, size_t available) {
    if (available == 0) {
        throw DiscError("missing ISO9660 directory record");
    }
    const size_t length = bytes[0];
    if (length < 34 || length > available) {
        throw DiscError("invalid ISO9660 directory record length");
    }
    const size_t nameLength = bytes[32];
    if (nameLength == 0 || 33U + nameLength > length) {
        throw DiscError("invalid ISO9660 file identifier");
    }
    if (loadBoth16(bytes + 28, bytes + 30) != 1) {
        throw DiscError("unsupported ISO9660 volume sequence number");
    }

    const uint8_t* rawName = bytes + 33;
    const bool special = nameLength == 1 && (rawName[0] == 0 || rawName[0] == 1);
    return ParsedRecord{
        FileEntry{
            loadBoth32(bytes + 2, bytes + 6),
            loadBoth32(bytes + 10, bytes + 14),
            (bytes[25] & 2U) != 0,
            std::string(reinterpret_cast<const char*>(rawName), nameLength)
        },
        special
    };
}

void readExact(const std::shared_ptr<FileSource>& source, uint64_t imageSize,
               uint64_t offset, void* buffer, size_t size) {
    if (offset > imageSize || size > imageSize - offset) {
        throw DiscError("disc read is outside the image");
    }
    std::string error;
    if (!source->readAt(offset, buffer, size, error)) {
        throw DiscError(error.empty() ? "disc read failed" : error);
    }
}

std::pair<std::string, std::string> firstWord(const std::string& line) {
    const size_t split = line.find_first_of(" \t");
    if (split == std::string::npos) {
        return {line, ""};
    }
    return {line.substr(0, split), trim(line.substr(split + 1))};
}

}

bool DiscIdentity::matchesExpected() const {
    return bytes == kExpectedDiscBytes && crc32 == kExpectedDiscCrc32 &&
           sha1 == kExpectedDiscSha1;
}

Disc::Disc(std::shared_ptr<FileSource> source)
    : source_(std::move(source)), bytes_(0), sectors_(0) {
    if (!source_) {
        throw DiscError("no disc source");
    }
    bytes_ = source_->size();
    if (bytes_ == 0 || bytes_ % kRawSectorSize != 0) {
        throw DiscError("BIN size is not a nonzero multiple of 2352 bytes");
    }
    const uint64_t sectors = bytes_ / kRawSectorSize;
    if (sectors > std::numeric_limits<uint32_t>::max()) {
        throw DiscError("disc has too many sectors");
    }
    sectors_ = static_cast<uint32_t>(sectors);
}

uint32_t Disc::sectorCount() const {
    return sectors_;
}

std::array<uint8_t, kRawSectorSize> Disc::readRaw(uint32_t lba) const {
    if (lba >= sectors_) {
        throw DiscError("sector is outside the image");
    }
    std::array<uint8_t, kRawSectorSize> out{};
    readExact(source_, bytes_, static_cast<uint64_t>(lba) * kRawSectorSize, out.data(), out.size());
    return out;
}

std::array<uint8_t, kSectorDataSize> Disc::readData(uint32_t lba) const {
    const auto raw = readRaw(lba);
    std::array<uint8_t, kSectorDataSize> out{};
    std::copy_n(raw.data() + kSectorDataOffset, out.size(), out.data());
    return out;
}

bool Disc::isForm2(uint32_t lba) const {
    const auto raw = readRaw(lba);
    return (raw[kSubmodeOffset] & kSubmodeForm2) != 0;
}

DiscIdentity Disc::verifyIdentity() const {
    Crc32 crc;
    Sha1 sha;
    std::vector<uint8_t> buffer(kRawSectorSize * 256U);
    uint64_t offset = 0;
    while (offset < bytes_) {
        const size_t chunk = static_cast<size_t>(std::min<uint64_t>(buffer.size(), bytes_ - offset));
        readExact(source_, bytes_, offset, buffer.data(), chunk);
        crc.update(buffer.data(), chunk);
        sha.update(buffer.data(), chunk);
        offset += chunk;
    }
    return DiscIdentity{bytes_, sectors_, crc.final(), sha.finalHex()};
}

Disc::Record Disc::rootRecord() const {
    if (sectors_ <= 16) {
        throw DiscError("disc has no primary volume descriptor");
    }
    const auto pvd = readData(16);
    if (pvd[0] != 1 || std::memcmp(pvd.data() + 1, "CD001", 5) != 0 || pvd[6] != 1) {
        throw DiscError("invalid ISO9660 primary volume descriptor");
    }
    const ParsedRecord parsed = parseRecord(pvd.data() + 156, pvd.size() - 156);
    if (!parsed.entry.isDirectory) {
        throw DiscError("ISO9660 root is not a directory");
    }
    return Record{parsed.entry, parsed.special};
}

std::vector<Disc::Record> Disc::readDirectory(const FileEntry& directory) const {
    if (!directory.isDirectory) {
        throw DiscError("ISO9660 entry is not a directory");
    }
    std::vector<Record> out;
    const uint64_t sectorCount = (static_cast<uint64_t>(directory.size) + kSectorDataSize - 1U) /
                                 kSectorDataSize;
    for (uint64_t index = 0; index < sectorCount; ++index) {
        const uint64_t lba = static_cast<uint64_t>(directory.lba) + index;
        if (lba >= sectors_) {
            throw DiscError("ISO9660 directory extent is outside the image");
        }
        const auto data = readData(static_cast<uint32_t>(lba));
        size_t position = 0;
        while (position < data.size()) {
            const size_t length = data[position];
            if (length == 0) {
                break;
            }
            if (length > data.size() - position) {
                throw DiscError("ISO9660 record crosses a sector boundary");
            }
            const ParsedRecord parsed = parseRecord(data.data() + position, data.size() - position);
            out.push_back(Record{parsed.entry, parsed.special});
            position += length;
        }
    }
    return out;
}

std::optional<FileEntry> Disc::find(const std::string& path) const {
    Record current = rootRecord();
    const std::vector<std::string> parts = splitPath(path);
    for (const std::string& part : parts) {
        if (!current.entry.isDirectory) {
            return std::nullopt;
        }
        const std::string wanted = asciiLower(stripVersion(part));
        bool found = false;
        for (const Record& record : readDirectory(current.entry)) {
            if (!record.special && asciiLower(stripVersion(record.entry.name)) == wanted) {
                current = record;
                found = true;
                break;
            }
        }
        if (!found) {
            return std::nullopt;
        }
    }
    return current.entry;
}

std::vector<uint8_t> Disc::readExtent(uint32_t lba, uint32_t size, size_t maxBytes) const {
    if (size > maxBytes) {
        throw DiscError("file exceeds the configured read limit");
    }
    std::vector<uint8_t> out;
    out.reserve(size);
    const uint64_t sectorCount = (static_cast<uint64_t>(size) + kSectorDataSize - 1U) /
                                 kSectorDataSize;
    for (uint64_t index = 0; index < sectorCount; ++index) {
        const uint64_t current = static_cast<uint64_t>(lba) + index;
        if (current >= sectors_) {
            throw DiscError("file extent is outside the image");
        }
        const auto data = readData(static_cast<uint32_t>(current));
        const size_t remaining = size - out.size();
        const size_t take = std::min(remaining, data.size());
        out.insert(out.end(), data.begin(), data.begin() + take);
    }
    return out;
}

std::optional<std::vector<uint8_t>> Disc::readFile(const std::string& path, size_t maxBytes) const {
    const auto entry = find(path);
    if (!entry) {
        return std::nullopt;
    }
    if (entry->isDirectory) {
        throw DiscError("cannot read a directory as a file");
    }
    return readExtent(entry->lba, entry->size, maxBytes);
}

std::string Disc::bootName() const {
    const auto cnf = readFile("SYSTEM.CNF", 4096);
    if (!cnf) {
        return {};
    }
    return parseBootName(std::string(cnf->begin(), cnf->end()));
}

CueSheet parseCue(const std::string& text) {
    std::optional<std::string> binary;
    unsigned int tracks = 0;
    std::istringstream input(text);
    std::string line;
    bool firstLine = true;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (firstLine && line.size() >= 3 &&
            static_cast<uint8_t>(line[0]) == 0xef &&
            static_cast<uint8_t>(line[1]) == 0xbb &&
            static_cast<uint8_t>(line[2]) == 0xbf) {
            line.erase(0, 3);
        }
        firstLine = false;
        line = trim(line);
        if (line.empty()) {
            continue;
        }
        const auto word = firstWord(line);
        const std::string command = asciiUpper(word.first);
        const std::string& rest = word.second;
        if (command == "FILE") {
            if (binary) {
                throw DiscError("CUE contains more than one FILE");
            }
            std::string name;
            std::string kind;
            if (!rest.empty() && rest.front() == '"') {
                const size_t close = rest.rfind('"');
                if (close == std::string::npos || close == 0) {
                    throw DiscError("CUE FILE has an unterminated quote");
                }
                name = rest.substr(1, close - 1);
                kind = trim(rest.substr(close + 1));
            } else {
                const size_t split = rest.find_last_of(" \t");
                if (split == std::string::npos) {
                    throw DiscError("CUE FILE has no type");
                }
                name = rest.substr(0, split);
                kind = trim(rest.substr(split + 1));
            }
            if (!equalsIgnoreCase(kind, "BINARY") || !safeRelativePath(name)) {
                throw DiscError("CUE FILE must be a safe relative BINARY path");
            }
            binary = name;
        } else if (command == "TRACK") {
            ++tracks;
            std::istringstream fields(rest);
            std::string number;
            std::string mode;
            fields >> number >> mode;
            if (tracks != 1 || number != "01" || !equalsIgnoreCase(mode, "MODE2/2352")) {
                throw DiscError("CUE must contain one TRACK 01 MODE2/2352");
            }
        } else if (command == "INDEX") {
            std::istringstream fields(rest);
            std::string number;
            std::string position;
            fields >> number >> position;
            if (number == "01" && position != "00:00:00") {
                throw DiscError("CUE INDEX 01 must be 00:00:00");
            }
        }
    }
    if (!binary) {
        throw DiscError("CUE has no FILE");
    }
    if (tracks != 1) {
        throw DiscError("CUE must contain exactly one track");
    }
    return CueSheet{*binary};
}

std::string parseBootName(const std::string& systemCnf) {
    std::istringstream input(systemCnf);
    std::string line;
    while (std::getline(input, line)) {
        line = trim(line);
        if (line.size() < 4 || !equalsIgnoreCase(line.substr(0, 4), "BOOT")) {
            continue;
        }
        const size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        std::string value = trim(line.substr(equals + 1));
        const size_t separator = value.find_last_of("\\:/");
        if (separator != std::string::npos) {
            value = value.substr(separator + 1);
        }
        value = asciiUpper(stripVersion(trim(value)));
        if (!value.empty()) {
            return value;
        }
    }
    return {};
}

}
