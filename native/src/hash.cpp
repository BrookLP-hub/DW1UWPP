#include <dw1/hash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace dw1 {
namespace {

uint32_t rotateLeft(uint32_t value, unsigned int count) {
    return (value << count) | (value >> (32U - count));
}

uint32_t loadBe32(const uint8_t* bytes) {
    return (static_cast<uint32_t>(bytes[0]) << 24) |
           (static_cast<uint32_t>(bytes[1]) << 16) |
           (static_cast<uint32_t>(bytes[2]) << 8) |
           static_cast<uint32_t>(bytes[3]);
}

void storeBe32(uint8_t* bytes, uint32_t value) {
    bytes[0] = static_cast<uint8_t>(value >> 24);
    bytes[1] = static_cast<uint8_t>(value >> 16);
    bytes[2] = static_cast<uint8_t>(value >> 8);
    bytes[3] = static_cast<uint8_t>(value);
}

std::string hexBytes(const uint8_t* bytes, size_t size) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(size * 2, '\0');
    for (size_t i = 0; i < size; ++i) {
        out[i * 2] = digits[bytes[i] >> 4];
        out[i * 2 + 1] = digits[bytes[i] & 0x0f];
    }
    return out;
}

}

Crc32::Crc32() : value_(0xffffffffU) {
}

void Crc32::update(const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t crc = value_;
    for (size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (unsigned int bit = 0; bit < 8; ++bit) {
            const uint32_t mask = static_cast<uint32_t>(-static_cast<int32_t>(crc & 1U));
            crc = (crc >> 1) ^ (0xedb88320U & mask);
        }
    }
    value_ = crc;
}

uint32_t Crc32::final() const {
    return value_ ^ 0xffffffffU;
}

Sha1::Sha1()
    : state_{0x67452301U, 0xefcdab89U, 0x98badcfeU, 0x10325476U, 0xc3d2e1f0U},
      blockSize_(0),
      totalBytes_(0) {
}

void Sha1::transform(const uint8_t* block) {
    std::array<uint32_t, 80> words{};
    for (size_t i = 0; i < 16; ++i) {
        words[i] = loadBe32(block + i * 4);
    }
    for (size_t i = 16; i < words.size(); ++i) {
        words[i] = rotateLeft(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
    }

    uint32_t a = state_[0];
    uint32_t b = state_[1];
    uint32_t c = state_[2];
    uint32_t d = state_[3];
    uint32_t e = state_[4];

    for (size_t i = 0; i < words.size(); ++i) {
        uint32_t f;
        uint32_t k;
        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = 0x5a827999U;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = 0x6ed9eba1U;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8f1bbcdcU;
        } else {
            f = b ^ c ^ d;
            k = 0xca62c1d6U;
        }
        const uint32_t temp = rotateLeft(a, 5) + f + e + k + words[i];
        e = d;
        d = c;
        c = rotateLeft(b, 30);
        b = a;
        a = temp;
    }

    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
}

void Sha1::update(const void* data, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    totalBytes_ += size;
    while (size > 0) {
        const size_t take = std::min(size, block_.size() - blockSize_);
        std::memcpy(block_.data() + blockSize_, bytes, take);
        blockSize_ += take;
        bytes += take;
        size -= take;
        if (blockSize_ == block_.size()) {
            transform(block_.data());
            blockSize_ = 0;
        }
    }
}

std::array<uint8_t, 20> Sha1::final() {
    const uint64_t totalBits = totalBytes_ * 8ULL;
    const uint8_t paddingStart = 0x80;
    update(&paddingStart, 1);

    const uint8_t zero = 0;
    while (blockSize_ != 56) {
        update(&zero, 1);
    }

    uint8_t length[8];
    for (size_t i = 0; i < sizeof(length); ++i) {
        length[i] = static_cast<uint8_t>(totalBits >> ((7 - i) * 8));
    }
    update(length, sizeof(length));

    std::array<uint8_t, 20> digest{};
    for (size_t i = 0; i < state_.size(); ++i) {
        storeBe32(digest.data() + i * 4, state_[i]);
    }
    return digest;
}

std::string Sha1::finalHex() {
    const auto digest = final();
    return hexBytes(digest.data(), digest.size());
}

std::string hex32(uint32_t value) {
    char text[9];
    std::snprintf(text, sizeof(text), "%08X", value);
    return text;
}

}
