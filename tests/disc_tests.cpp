#include <dw1/disc.h>
#include <dw1/hash.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using dw1::Disc;
using dw1::DiscError;
using dw1::FileSource;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template <typename F>
void expectDiscError(F&& function, const std::string& message) {
    try {
        function();
    } catch (const DiscError&) {
        return;
    }
    throw std::runtime_error(message);
}

class MemorySource final : public FileSource {
public:
    explicit MemorySource(std::shared_ptr<std::vector<uint8_t>> bytes) : bytes_(std::move(bytes)) {
    }

    uint64_t size() const override {
        return bytes_->size();
    }

    bool readAt(uint64_t offset, void* buffer, size_t size, std::string& error) override {
        if (offset > bytes_->size() || size > bytes_->size() - offset) {
            error = "memory read outside image";
            return false;
        }
        std::memcpy(buffer, bytes_->data() + offset, size);
        return true;
    }

private:
    std::shared_ptr<std::vector<uint8_t>> bytes_;
};

void storeLe16(std::vector<uint8_t>& out, size_t offset, uint16_t value) {
    out[offset] = static_cast<uint8_t>(value);
    out[offset + 1] = static_cast<uint8_t>(value >> 8);
}

void storeBe16(std::vector<uint8_t>& out, size_t offset, uint16_t value) {
    out[offset] = static_cast<uint8_t>(value >> 8);
    out[offset + 1] = static_cast<uint8_t>(value);
}

void storeLe32(std::vector<uint8_t>& out, size_t offset, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) {
        out[offset + i] = static_cast<uint8_t>(value >> (i * 8));
    }
}

void storeBe32(std::vector<uint8_t>& out, size_t offset, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) {
        out[offset + i] = static_cast<uint8_t>(value >> ((3 - i) * 8));
    }
}

std::vector<uint8_t> record(const std::vector<uint8_t>& name, uint32_t lba,
                            uint32_t size, bool directory) {
    const size_t padding = name.size() % 2 == 0 ? 1 : 0;
    std::vector<uint8_t> out(33 + name.size() + padding, 0);
    out[0] = static_cast<uint8_t>(out.size());
    storeLe32(out, 2, lba);
    storeBe32(out, 6, lba);
    storeLe32(out, 10, size);
    storeBe32(out, 14, size);
    out[25] = directory ? 2 : 0;
    storeLe16(out, 28, 1);
    storeBe16(out, 30, 1);
    out[32] = static_cast<uint8_t>(name.size());
    std::copy(name.begin(), name.end(), out.begin() + 33);
    return out;
}

std::vector<uint8_t> name(const std::string& value) {
    return std::vector<uint8_t>(value.begin(), value.end());
}

class SyntheticDisc {
public:
    explicit SyntheticDisc(uint32_t sectors = 26)
        : bytes_(std::make_shared<std::vector<uint8_t>>(sectors * dw1::kRawSectorSize, 0)) {
    }

    void put(uint32_t lba, size_t offset, const std::vector<uint8_t>& data) {
        const size_t start = lba * dw1::kRawSectorSize + dw1::kSectorDataOffset + offset;
        expect(start + data.size() <= bytes_->size() && offset + data.size() <= dw1::kSectorDataSize,
               "synthetic write outside sector");
        std::copy(data.begin(), data.end(), bytes_->begin() + start);
    }

    void setSubmode(uint32_t lba, uint8_t value) {
        (*bytes_)[lba * dw1::kRawSectorSize + dw1::kSubmodeOffset] = value;
    }

    std::shared_ptr<std::vector<uint8_t>> bytes() const {
        return bytes_;
    }

private:
    std::shared_ptr<std::vector<uint8_t>> bytes_;
};

std::shared_ptr<MemorySource> source(const std::shared_ptr<std::vector<uint8_t>>& bytes) {
    return std::make_shared<MemorySource>(bytes);
}

SyntheticDisc makeDisc() {
    SyntheticDisc disc;
    std::vector<uint8_t> pvd(dw1::kSectorDataSize, 0);
    pvd[0] = 1;
    std::memcpy(pvd.data() + 1, "CD001", 5);
    pvd[6] = 1;
    const auto root = record({0}, 18, dw1::kSectorDataSize, true);
    std::copy(root.begin(), root.end(), pvd.begin() + 156);
    disc.put(16, 0, pvd);

    const std::string cnf = "BOOT = cdrom:\\SLUS_010.32;1\n";
    std::vector<uint8_t> title(5000);
    for (size_t i = 0; i < title.size(); ++i) {
        title[i] = static_cast<uint8_t>((i * 37U) % 251U);
    }

    std::vector<uint8_t> rootData;
    const auto addRoot = [&rootData](const std::vector<uint8_t>& value) {
        rootData.insert(rootData.end(), value.begin(), value.end());
    };
    addRoot(record({0}, 18, dw1::kSectorDataSize, true));
    addRoot(record({1}, 18, dw1::kSectorDataSize, true));
    addRoot(record(name("SUB"), 19, dw1::kSectorDataSize, true));
    addRoot(record(name("SYSTEM.CNF;1"), 20, static_cast<uint32_t>(cnf.size()), false));
    addRoot(record(name("TITLE.TIM;1"), 21, static_cast<uint32_t>(title.size()), false));
    addRoot(record(name("SLUS_010.32;1"), 24, 4, false));
    disc.put(18, 0, rootData);

    std::vector<uint8_t> subData;
    const auto special0 = record({0}, 19, dw1::kSectorDataSize, true);
    const auto special1 = record({1}, 18, dw1::kSectorDataSize, true);
    const auto bfile = record(name("B.BIN;1"), 25, 10, false);
    subData.insert(subData.end(), special0.begin(), special0.end());
    subData.insert(subData.end(), special1.begin(), special1.end());
    subData.insert(subData.end(), bfile.begin(), bfile.end());
    disc.put(19, 0, subData);
    disc.put(20, 0, std::vector<uint8_t>(cnf.begin(), cnf.end()));
    disc.put(21, 0, std::vector<uint8_t>(title.begin(), title.begin() + dw1::kSectorDataSize));
    disc.put(22, 0, std::vector<uint8_t>(title.begin() + dw1::kSectorDataSize,
                                        title.begin() + 2 * dw1::kSectorDataSize));
    disc.put(23, 0, std::vector<uint8_t>(title.begin() + 2 * dw1::kSectorDataSize, title.end()));
    disc.put(24, 0, name("BOOT"));
    disc.put(25, 0, name("0123456789"));
    disc.setSubmode(25, dw1::kSubmodeForm2);
    return disc;
}

void testHashes() {
    dw1::Crc32 crc;
    crc.update("123456789", 9);
    expect(crc.final() == 0xcbf43926U, "CRC32 standard vector");
    expect(dw1::hex32(crc.final()) == "CBF43926", "CRC32 formatting");

    dw1::Sha1 sha;
    sha.update("a", 1);
    sha.update("bc", 2);
    expect(sha.finalHex() == "a9993e364706816aba3e25717850c26c9cd0d89d", "SHA1 abc");

    dw1::Sha1 empty;
    expect(empty.finalHex() == "da39a3ee5e6b4b0d3255bfef95601890afd80709", "SHA1 empty");

    const std::string longVector =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    dw1::Sha1 longHash;
    for (size_t offset = 0; offset < longVector.size(); offset += 7) {
        const size_t take = std::min<size_t>(7, longVector.size() - offset);
        longHash.update(longVector.data() + offset, take);
    }
    expect(longHash.finalHex() == "84983e441c3bd26ebaae4aa1f95129e5e54670f1",
           "SHA1 multi-block vector");

    dw1::Sha1 million;
    const std::string chunk(1000, 'a');
    for (unsigned int i = 0; i < 1000; ++i) {
        million.update(chunk.data(), chunk.size());
    }
    expect(million.finalHex() == "34aa973cd4c4daa4f61eeb2bdbad27316534016f", "SHA1 million a");

    struct Vector {
        size_t size;
        const char* crc;
        const char* sha;
    };
    const std::array<Vector, 16> vectors{{
        {0, "00000000", "da39a3ee5e6b4b0d3255bfef95601890afd80709"},
        {1, "45D03605", "067d5096f219c64b53bb1c7d5e3754285b565a47"},
        {55, "E6C5DACC", "c4622048cfef59b72875839ee7ae1cbcf55e7658"},
        {56, "1A337BD7", "ddc12942656468475970fa4fa49161f52ed138e4"},
        {57, "68C8EAF3", "c3299df7d6a56509d38a55d09ccf403d4a56d044"},
        {63, "BAE609D9", "7f8c3fa49f1297bd8b9feb964b6b419987f9f0d1"},
        {64, "FFBAE609", "a334b47180c61fd522f99905ec02c36f9e848211"},
        {65, "4A2F75D7", "dd27d9eb923d39687e10872c3e8133ba2f0a68a1"},
        {127, "226E9192", "b2b4bfd7b2112a167b77a600cca227593523c406"},
        {128, "68F0B719", "3b1953091899492377f686c266b81d84b5d40f70"},
        {129, "CC6BED52", "4fd6558b2a93925fb7129447e1d1fac8cff56287"},
        {255, "6626D95D", "76ec145943a27a1334b84aeb3a9e44cd20d8c5c4"},
        {256, "8ED7A350", "4a9c5b9e5e368da9991013119fb90628b1c1f319"},
        {257, "2E35B052", "fd9b3aed5c02eaa88a6798a27a3b70a675539f91"},
        {1000, "C3905A1D", "2c4169b2993df842a68ce33d5a1120339ab1057f"},
        {1000000, "3AB36551", "728afa9e575453097cc172c4dd31dd5de4574e6f"}
    }};
    for (const Vector& vector : vectors) {
        std::vector<uint8_t> data(vector.size);
        for (size_t i = 0; i < data.size(); ++i) {
            data[i] = static_cast<uint8_t>((i * 37U + 11U) % 256U);
        }
        dw1::Crc32 boundaryCrc;
        dw1::Sha1 boundarySha;
        for (size_t offset = 0; offset < data.size(); offset += 13) {
            const size_t take = std::min<size_t>(13, data.size() - offset);
            boundaryCrc.update(data.data() + offset, take);
            boundarySha.update(data.data() + offset, take);
        }
        expect(dw1::hex32(boundaryCrc.final()) == vector.crc, "CRC32 boundary vector");
        expect(boundarySha.finalHex() == vector.sha, "SHA1 boundary vector");
    }
}

void testCue() {
    const auto cue = dw1::parseCue(
        "FILE \"Digimon World (USA).bin\" BINARY\r\n"
        "  TRACK 01 MODE2/2352\r\n"
        "    INDEX 01 00:00:00\r\n");
    expect(cue.binaryPath == "Digimon World (USA).bin", "CUE quoted BIN");
    expect(dw1::parseCue("FILE game.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n")
               .binaryPath == "game.bin",
           "CUE unquoted BIN");

    const std::array<std::string, 6> invalid{
        "FILE \"../game.bin\" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n",
        "FILE \"/game.bin\" BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n",
        "FILE game.bin BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00\n",
        "FILE game.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:02:00\n",
        "FILE a.bin BINARY\nFILE b.bin BINARY\nTRACK 01 MODE2/2352\nINDEX 01 00:00:00\n",
        "FILE game.bin BINARY\nTRACK 01 MODE2/2352\nTRACK 02 AUDIO\nINDEX 01 00:00:00\n"
    };
    for (const std::string& text : invalid) {
        expectDiscError([&text] { (void)dw1::parseCue(text); }, "invalid CUE accepted");
    }
}

void testDiscReads() {
    auto synthetic = makeDisc();
    Disc disc(source(synthetic.bytes()));
    expect(disc.sectorCount() == 26, "sector count");
    expect(disc.isForm2(25), "Form2 submode");
    expect(!disc.isForm2(24), "Form1 submode");

    const auto title = disc.readFile("title.tim");
    expect(title && title->size() == 5000, "cross-sector file size");
    for (size_t i = 0; i < title->size(); ++i) {
        expect((*title)[i] == static_cast<uint8_t>((i * 37U) % 251U), "cross-sector file data");
    }

    const auto b = disc.readFile("/sub/b.bin;1");
    expect(b && std::string(b->begin(), b->end()) == "0123456789", "nested case-insensitive file");
    expect(!disc.find("MISSING.BIN"), "missing file");
    expect(disc.bootName() == dw1::kExpectedBootName, "boot name");
    expectDiscError([&disc] { (void)disc.readFile("SUB"); }, "directory read as file");
    expectDiscError([&disc] { (void)disc.readFile("TITLE.TIM", 100); }, "read limit ignored");
    expectDiscError([&disc] { (void)disc.readRaw(26); }, "out-of-range sector");

    const auto identity = disc.verifyIdentity();
    dw1::Crc32 crc;
    dw1::Sha1 sha;
    crc.update(synthetic.bytes()->data(), synthetic.bytes()->size());
    sha.update(synthetic.bytes()->data(), synthetic.bytes()->size());
    expect(identity.bytes == synthetic.bytes()->size(), "identity byte count");
    expect(identity.sectors == 26, "identity sector count");
    expect(identity.crc32 == crc.final(), "streaming CRC32");
    expect(identity.sha1 == sha.finalHex(), "streaming SHA1");
    expect(!identity.matchesExpected(), "synthetic image unexpectedly matched retail identity");
}

void testInvalidDisc() {
    expectDiscError([] {
        auto bytes = std::make_shared<std::vector<uint8_t>>(100, 0);
        Disc disc(source(bytes));
    }, "partial sector accepted");

    auto synthetic = makeDisc();
    (*synthetic.bytes())[16 * dw1::kRawSectorSize + dw1::kSectorDataOffset] = 0;
    Disc badPvd(source(synthetic.bytes()));
    expectDiscError([&badPvd] { (void)badPvd.find("/"); }, "bad PVD accepted");

    auto mismatched = makeDisc();
    const size_t rootSizeBigEndian = 18 * dw1::kRawSectorSize + dw1::kSectorDataOffset + 14;
    (*mismatched.bytes())[rootSizeBigEndian] ^= 0xff;
    Disc badRecord(source(mismatched.bytes()));
    expectDiscError([&badRecord] { (void)badRecord.find("/SUB"); }, "both-endian mismatch accepted");
}

}

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"hashes", testHashes},
        {"cue", testCue},
        {"disc reads", testDiscReads},
        {"invalid disc", testInvalidDisc}
    };
    try {
        for (const auto& test : tests) {
            test.second();
            std::cout << "[PASS] " << test.first << '\n';
        }
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
    std::cout << tests.size() << " portable test groups passed\n";
    return 0;
}
