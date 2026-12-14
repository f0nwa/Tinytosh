#ifndef OTA_VERSION_H
#define OTA_VERSION_H

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

class OtaVersion {
public:
    bool parse(const char* text) {
        if (!text) return false;

        std::array<uint32_t, 3> core{};
        uint32_t ruRev = 0;
        std::vector<PreIdent> pre;

        if (!readNumber(text, core[0]) || *text++ != '.' ||
            !readNumber(text, core[1]) || *text++ != '.' ||
            !readNumber(text, core[2])) {
            return false;
        }

        // Legacy fork revision suffix: X.Y.Z-ru.N (treated as post-release revision > X.Y.Z)
        if (std::strncmp(text, "-ru.", 4) == 0) {
            text += 4;
            if (!readNumber(text, ruRev)) return false;
            if (*text != '\0' && *text != '-' && *text != '+') return false;
        }

        // Standard SemVer 2.0.0 pre-release suffix: -alpha.1, -beta.2, -rc.1, etc.
        if (*text == '-') {
            ++text;
            if (!parsePreRelease(text, pre)) return false;
        }

        // Optional SemVer 2.0.0 build metadata (+...): validated, ignored in precedence
        if (*text == '+') {
            ++text;
            if (!validateBuildMetadata(text)) return false;
        }

        if (*text != '\0') return false;

        coreParts = core;
        ruRevision = ruRev;
        preRelease = std::move(pre);
        return true;
    }

    bool operator>(const OtaVersion& other) const {
        if (coreParts != other.coreParts) {
            return coreParts > other.coreParts;
        }
        if (ruRevision != other.ruRevision) {
            return ruRevision > other.ruRevision;
        }

        // SemVer 2.0.0 §11.3: a normal version has higher precedence than a pre-release
        const bool thisIsPre = !preRelease.empty();
        const bool otherIsPre = !other.preRelease.empty();
        if (!thisIsPre && !otherIsPre) return false;
        if (!thisIsPre && otherIsPre) return true;
        if (thisIsPre && !otherIsPre) return false;

        // SemVer 2.0.0 §11.4: compare dot-separated pre-release identifiers left to right
        const size_t minLen = preRelease.size() < other.preRelease.size()
                                  ? preRelease.size()
                                  : other.preRelease.size();
        for (size_t i = 0; i < minLen; ++i) {
            const PreIdent& a = preRelease[i];
            const PreIdent& b = other.preRelease[i];
            if (a.isNumeric && b.isNumeric) {
                if (a.num != b.num) return a.num > b.num;
            } else if (a.isNumeric != b.isNumeric) {
                // Numeric identifiers always have lower precedence than non-numeric
                return !a.isNumeric;
            } else {
                if (a.text != b.text) return a.text > b.text;
            }
        }
        return preRelease.size() > other.preRelease.size();
    }

private:
    struct PreIdent {
        bool isNumeric = false;
        uint32_t num = 0;
        std::string text;
    };

    static bool isIdentChar(char c) {
        return (c >= '0' && c <= '9') ||
               (c >= 'A' && c <= 'Z') ||
               (c >= 'a' && c <= 'z') ||
               c == '-';
    }

    static bool readNumber(const char*& text, uint32_t& result) {
        if (*text < '0' || *text > '9') return false;
        result = 0;
        if (*text == '0' && text[1] >= '0' && text[1] <= '9') {
            return false; // SemVer disallows leading zeros on numeric identifiers
        }
        do {
            const uint32_t digit = static_cast<uint32_t>(*text++ - '0');
            if (result > (UINT32_MAX - digit) / 10) return false;
            result = result * 10 + digit;
        } while (*text >= '0' && *text <= '9');
        return true;
    }

    static bool parsePreRelease(const char*& text, std::vector<PreIdent>& out) {
        while (true) {
            const char* start = text;
            bool allDigits = true;
            while (isIdentChar(*text)) {
                if (*text < '0' || *text > '9') allDigits = false;
                ++text;
            }
            const size_t len = static_cast<size_t>(text - start);
            if (len == 0) return false;

            PreIdent ident;
            if (allDigits) {
                const char* numPtr = start;
                uint32_t val = 0;
                if (!readNumber(numPtr, val) || numPtr != text) return false;
                ident.isNumeric = true;
                ident.num = val;
            } else {
                ident.isNumeric = false;
                ident.text.assign(start, len);
            }
            out.push_back(std::move(ident));

            if (*text == '.') {
                ++text;
                continue;
            }
            return *text == '\0' || *text == '+';
        }
    }

    static bool validateBuildMetadata(const char*& text) {
        while (true) {
            const char* start = text;
            while (isIdentChar(*text)) {
                ++text;
            }
            if (text == start) return false;
            if (*text == '.') {
                ++text;
                continue;
            }
            return *text == '\0';
        }
    }

    std::array<uint32_t, 3> coreParts{};
    uint32_t ruRevision = 0;
    std::vector<PreIdent> preRelease;
};

#endif
