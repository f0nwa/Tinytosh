#ifndef OTA_VERSION_H
#define OTA_VERSION_H

#include <array>
#include <cstdint>
#include <cstring>

class OtaVersion {
public:
    bool parse(const char* text) {
        std::array<uint32_t, 4> version{};
        if (!readNumber(text, version[0]) || *text++ != '.' ||
            !readNumber(text, version[1]) || *text++ != '.' ||
            !readNumber(text, version[2])) return false;
        if (*text != '\0') {
            if (std::strncmp(text, "-ru.", 4) != 0) return false;
            text += 4;
            if (!readNumber(text, version[3]) || *text != '\0') return false;
        }
        parts = version;
        return true;
    }

    bool operator>(const OtaVersion& other) const { return parts > other.parts; }

private:
    static bool readNumber(const char*& text, uint32_t& result) {
        if (*text < '0' || *text > '9') return false;
        do {
            const uint32_t digit = *text++ - '0';
            if (result > (UINT32_MAX - digit) / 10) return false;
            result = result * 10 + digit;
        } while (*text >= '0' && *text <= '9');
        return true;
    }

    std::array<uint32_t, 4> parts{};
};

#endif
