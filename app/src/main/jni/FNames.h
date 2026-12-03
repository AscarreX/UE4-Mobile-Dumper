//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include "Memory.h"

struct FString {
    uintptr_t Data = 0;
    int32_t Count = 0;
    int32_t Max = 0;

    std::string toString() const {
        if (!Data || Count <= 0 || Count > 4096) return "";
        std::vector<uint16_t> chars = ReadArray<uint16_t>(Data, static_cast<size_t>(Count));
        if (chars.empty()) return "";
        std::string str;
        str.reserve(chars.size());
        for (uint16_t ch : chars) {
            if (ch == 0) break;
            str += (ch < 128) ? static_cast<char>(ch) : '?';
        }
        return str;
    }
};

struct WideStr {
    static bool is_surrogate(uint16_t uc) {
        return (uc - 0xd800u) < 2048u;
    }

    static bool is_high_surrogate(uint16_t uc) {
        return (uc & 0xfffffc00) == 0xd800;
    }

    static bool is_low_surrogate(uint16_t uc) {
        return (uc & 0xfffffc00) == 0xdc00;
    }

    static uint32_t surrogate_to_utf32(uint16_t high, uint16_t low) {
        return (static_cast<uint32_t>(high) << 10) + low - 0x35fdc00u;
    }

    static std::string getString(uintptr_t StrPtr, int StrLength) {
        if (StrLength <= 0 || StrLength > 1024) return "";
        std::vector<uint16_t> source = ReadArray<uint16_t>(StrPtr, static_cast<size_t>(StrLength));
        if (source.size() < static_cast<size_t>(StrLength)) return "";

        std::string out;
        out.reserve(static_cast<size_t>(StrLength) * 3);

        for (size_t i = 0; i < source.size(); ++i) {
            uint32_t cp = source[i];
            if (is_surrogate(source[i])) {
                if (is_high_surrogate(source[i]) && (i + 1) < source.size() && is_low_surrogate(source[i + 1])) {
                    cp = surrogate_to_utf32(source[i], source[i + 1]);
                    ++i;
                } else {
                    cp = '?';
                }
            }
            if (cp <= 0x7Fu) {
                out.push_back(static_cast<char>(cp));
            } else if (cp <= 0x7FFu) {
                out.push_back(static_cast<char>(0xC0u | ((cp >> 6) & 0x1Fu)));
                out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
            } else if (cp <= 0xFFFFu) {
                out.push_back(static_cast<char>(0xE0u | ((cp >> 12) & 0x0Fu)));
                out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
            } else {
                out.push_back(static_cast<char>(0xF0u | ((cp >> 18) & 0x07u)));
                out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
                out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
            }
        }
        return out;
    }
};

inline std::unordered_map<uint32_t, std::string> g_FNameCache;

inline void ClearFNameCache() {
    g_FNameCache.clear();
}

inline std::string GetNameFromFName(uint32_t index) {
    auto cached = g_FNameCache.find(index);
    if (cached != g_FNameCache.end()) {
        return cached->second;
    }

    std::string result = "None";

    if (Offsets::isUE423) {
        uint32_t Block = index >> 16;
        uint16_t Offset = static_cast<uint16_t>(index & 0xFFFF);

        uintptr_t FNamePool = (Memory.ModuleBase + Offsets::GNames) + Offsets::GNamesToFNamePool;
        uintptr_t NamePoolChunk = Read<uintptr_t>(FNamePool + Offsets::FNamePoolToBlocks + (static_cast<uintptr_t>(Block) * Offsets::PointerSize));
        if (!IsCanonicalUserAddress(NamePoolChunk)) {
            return result;
        }

        uintptr_t FNameEntry = NamePoolChunk + (Offsets::FNameStride * Offset);
        uint16_t FNameEntryHeader = Read<uint16_t>(FNameEntry + Offsets::FNameEntryHeader);
        uintptr_t StrPtr = FNameEntry + Offsets::FNameEntryToString;
        int StrLength = static_cast<int>(FNameEntryHeader >> Offsets::FNameEntryToLenBit);
        bool wide = (FNameEntryHeader & 1) != 0;

        if (StrLength > 0 && StrLength < 250) {
            result = wide ? WideStr::getString(StrPtr, StrLength) : ReadStringNew(StrPtr, static_cast<size_t>(StrLength));
            if (Offsets::isXorDecrypt && !result.empty()) {
                result = DecryptXorCypher(result);
            }
            if (result.empty()) result = "None";
        }
    } else {
        uintptr_t TNameEntryArray = 0;
        if (Offsets::isDereferencing) {
            TNameEntryArray = Read<uintptr_t>(Read<uintptr_t>(Memory.ModuleBase + Offsets::GNames));
        } else {
            TNameEntryArray = Read<uintptr_t>(Memory.ModuleBase + Offsets::GNames);
        }
        if (!IsCanonicalUserAddress(TNameEntryArray)) {
            return result;
        }

        uintptr_t FNameEntryArray = Read<uintptr_t>(TNameEntryArray + ((index / 0x4000) * Offsets::PointerSize));
        if (!IsCanonicalUserAddress(FNameEntryArray)) {
            return result;
        }
        uintptr_t FNameEntry = Read<uintptr_t>(FNameEntryArray + ((index % 0x4000) * Offsets::PointerSize));
        if (!IsCanonicalUserAddress(FNameEntry)) {
            return result;
        }

        result = ReadString(FNameEntry + Offsets::TNameEntryToNameString);
        if (Offsets::isXorDecrypt && !result.empty()) {
            result = DecryptXorCypher(result);
        }
        if (result.empty()) result = "None";
    }

    if (g_FNameCache.size() < 250000) {
        g_FNameCache.emplace(index, result);
    }
    return result;
}
