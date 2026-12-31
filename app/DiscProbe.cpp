#include "pch.h"
#include "DiscProbe.h"
#include "Logger.h"
#include "WindowsFileSource.h"

#include <dw1/disc.h>
#include <dw1/hash.h>

#include <cstdio>
#include <exception>
#include <memory>
#include <sstream>
#include <string>

namespace {

std::string jsonEscape(const std::string& value) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const unsigned char c : value) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                out += "\\u00";
                out += digits[c >> 4];
                out += digits[c & 0x0f];
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    return out;
}

bool writeText(const std::wstring& path, const std::string& text) {
    HANDLE file = ::CreateFile2(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                CREATE_ALWAYS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        LOGERR("CreateFile2(dw1-disc-result.json)");
        return false;
    }
    DWORD written = 0;
    const BOOL ok = ::WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    ::FlushFileBuffers(file);
    ::CloseHandle(file);
    if (!ok || written != text.size()) {
        LOGERR("WriteFile(dw1-disc-result.json)");
        return false;
    }
    return true;
}

DiscProbe::Result finish(const std::wstring& localState, DiscProbe::Result result) {
    std::ostringstream json;
    json << "{\"ok\":" << (result.ok ? "true" : "false")
         << ",\"bytes\":" << result.bytes
         << ",\"sectors\":" << result.sectors
         << ",\"crc32\":\"" << dw1::hex32(result.crc32) << "\""
         << ",\"sha1\":\"" << jsonEscape(result.sha1) << "\""
         << ",\"boot\":\"" << jsonEscape(result.boot) << "\""
         << ",\"error\":\"" << jsonEscape(result.error) << "\"}\n";
    if (localState.empty() || !writeText(localState + L"\\dw1-disc-result.json", json.str())) {
        result.ok = false;
        if (result.error.empty()) {
            result.error = "could not write dw1-disc-result.json";
        }
    }

    if (result.ok) {
        LOG("DW1UWP-DISC-OK bytes=%llu sectors=%u crc32=%s sha1=%s boot=%s",
            (unsigned long long)result.bytes, result.sectors,
            dw1::hex32(result.crc32).c_str(), result.sha1.c_str(), result.boot.c_str());
    } else {
        LOG("DW1UWP-DISC-FATAL: %s", result.error.c_str());
    }
    return result;
}

}

namespace DiscProbe {

Result verify(const std::wstring& localState) {
    Result result;
    try {
        if (localState.empty()) {
            throw dw1::DiscError("LocalState path is empty");
        }
        const std::wstring directory = localState + L"\\discs";
        const std::wstring cuePath = directory + L"\\Digimon World (USA).cue";
        const std::wstring binPath = directory + L"\\Digimon World (USA).bin";

        const auto cueSource = dw1::WindowsFileSource::open(cuePath);
        if (cueSource->size() == 0 || cueSource->size() > 4096) {
            throw dw1::DiscError("CUE size is outside the 1..4096 byte limit");
        }
        std::string cueText(static_cast<size_t>(cueSource->size()), '\0');
        std::string readError;
        if (!cueSource->readAt(0, cueText.data(), cueText.size(), readError)) {
            throw dw1::DiscError(readError);
        }
        const dw1::CueSheet cue = dw1::parseCue(cueText);
        if (cue.binaryPath != "Digimon World (USA).bin") {
            throw dw1::DiscError("CUE does not reference Digimon World (USA).bin");
        }

        const auto binSource = dw1::WindowsFileSource::open(binPath);
        const dw1::Disc disc(binSource);
        const dw1::DiscIdentity identity = disc.verifyIdentity();
        result.bytes = identity.bytes;
        result.sectors = identity.sectors;
        result.crc32 = identity.crc32;
        result.sha1 = identity.sha1;
        if (!identity.matchesExpected()) {
            char reason[1024];
            std::snprintf(reason, sizeof(reason),
                          "disc identity mismatch bytes=%llu crc32=%s sha1=%s",
                          (unsigned long long)identity.bytes,
                          dw1::hex32(identity.crc32).c_str(), identity.sha1.c_str());
            result.error = reason;
            return finish(localState, result);
        }

        result.boot = disc.bootName();
        if (result.boot != dw1::kExpectedBootName) {
            result.error = "unexpected SYSTEM.CNF boot name: " + result.boot;
            return finish(localState, result);
        }
        result.ok = true;
        return finish(localState, result);
    } catch (const std::exception& error) {
        result.error = error.what();
        return finish(localState, result);
    } catch (...) {
        result.error = "unknown disc verification exception";
        return finish(localState, result);
    }
}

}
