//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include <link.h>
#include "Offsets.h"

using CustomReadMemoryFn = bool(*)(uintptr_t address, void* outBuffer, size_t size);
inline CustomReadMemoryFn g_CustomReadMemory = nullptr;

struct MemRegion {
    uintptr_t Start = 0;
    uintptr_t End = 0;
    bool Readable = false;
    bool Writable = false;
    bool Executable = false;
    std::string Path;
};

inline std::vector<MemRegion> g_ReadableMaps;
inline std::chrono::steady_clock::time_point g_LastMapsRefresh{};
inline std::mutex g_MapsMutex;

inline uintptr_t StripArmTbiTag(uintptr_t addr) {
#if defined(__LP64__)
    return addr & 0x00FFFFFFFFFFFFFFULL;
#else
    return addr;
#endif
}

inline bool IsCanonicalUserAddress(uintptr_t addr) {
    uintptr_t untagged = StripArmTbiTag(addr);
#if defined(__LP64__)
    return untagged >= 0x10000ULL && untagged <= 0x0000FFFFFFFFFFFFULL;
#else
    return untagged >= 0x10000UL && untagged <= 0xFFF00000UL;
#endif
}

inline bool ContainsIgnoreCase(const std::string& haystack, const char* needle) {
    if (!needle || !*needle) return false;
    size_t nLen = std::strlen(needle);
    if (haystack.size() < nLen) return false;
    for (size_t i = 0; i + nLen <= haystack.size(); ++i) {
        size_t j = 0;
        while (j < nLen) {
            char a = haystack[i + j];
            char b = needle[j];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) break;
            ++j;
        }
        if (j == nLen) return true;
    }
    return false;
}

inline std::vector<MemRegion> ParseProcMaps() {
    std::vector<MemRegion> regions;
    FILE* fp = fopen("/proc/self/maps", "rt");
    if (!fp) return regions;

    char line[4096];
    while (fgets(line, sizeof(line), fp)) {
        char* p = line;
        char* end1 = nullptr;
        unsigned long long rawStart = std::strtoull(p, &end1, 16);
        if (!end1 || *end1 != '-') continue;
        char* end2 = nullptr;
        unsigned long long rawEnd = std::strtoull(end1 + 1, &end2, 16);
        if (!end2 || rawEnd <= rawStart) continue;

        p = end2;
        while (*p == ' ' || *p == '\t') ++p;
        if (!*p) continue;
        MemRegion r;
        r.Start = static_cast<uintptr_t>(rawStart);
        r.End = static_cast<uintptr_t>(rawEnd);
        r.Readable = (p[0] == 'r');
        r.Writable = (p[1] == 'w');
        r.Executable = (p[2] == 'x');

        for (int col = 0; col < 4 && *p; ++col) {
            while (*p && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ++p;
            while (*p == ' ' || *p == '\t') ++p;
        }
        if (*p && *p != '\n' && *p != '\r') {
            char* tail = p + std::strlen(p);
            while (tail > p && (tail[-1] == '\n' || tail[-1] == '\r' || tail[-1] == ' ' || tail[-1] == '\t')) {
                --tail;
            }
            if (tail > p) {
                r.Path.assign(p, static_cast<size_t>(tail - p));
            }
        }
        regions.push_back(std::move(r));
    }
    fclose(fp);
    return regions;
}

inline void RefreshReadableMaps() {
    std::vector<MemRegion> parsed = ParseProcMaps();
    std::vector<MemRegion> readable;
    readable.reserve(parsed.size());
    for (auto& r : parsed) {
        if (!r.Readable) continue;
        if (!readable.empty() && readable.back().End == r.Start && readable.back().Path == r.Path) {
            readable.back().End = r.End;
        } else {
            readable.push_back(std::move(r));
        }
    }
    std::lock_guard<std::mutex> lock(g_MapsMutex);
    g_ReadableMaps = std::move(readable);
    g_LastMapsRefresh = std::chrono::steady_clock::now();
}

inline std::vector<MemRegion> GetReadableMapsSnapshot() {
    bool needsRefresh = false;
    {
        std::lock_guard<std::mutex> lock(g_MapsMutex);
        needsRefresh = g_ReadableMaps.empty();
    }
    if (needsRefresh) {
        RefreshReadableMaps();
    }
    std::lock_guard<std::mutex> lock(g_MapsMutex);
    return g_ReadableMaps;
}

inline bool IsRangeInMapsSnapshot(const std::vector<MemRegion>& maps, uintptr_t untagged, size_t size) {
    if (size == 0 || untagged + size < untagged || maps.empty()) return false;
    auto it = std::upper_bound(
        maps.begin(), maps.end(), untagged,
        [](uintptr_t addr, const MemRegion& r) { return addr < r.Start; });
    if (it == maps.begin()) return false;
    --it;
    return untagged >= it->Start && (untagged + size) <= it->End;
}

inline bool IsReadableAddress(uintptr_t addr, size_t size) {
    if (!IsCanonicalUserAddress(addr)) return false;
    uintptr_t untagged = StripArmTbiTag(addr);

    bool shouldRefresh = false;
    {
        std::lock_guard<std::mutex> lock(g_MapsMutex);
        if (!g_ReadableMaps.empty() && IsRangeInMapsSnapshot(g_ReadableMaps, untagged, size)) {
            return true;
        }
        auto now = std::chrono::steady_clock::now();
        shouldRefresh = g_ReadableMaps.empty() ||
                        (now - g_LastMapsRefresh >= std::chrono::seconds(5));
    }
    if (!shouldRefresh) return false;
    RefreshReadableMaps();
    std::lock_guard<std::mutex> lock(g_MapsMutex);
    return IsRangeInMapsSnapshot(g_ReadableMaps, untagged, size);
}

struct PhdrMatchState {
    const char* Target = nullptr;
    bool Found = false;
    std::string MatchedName;
    uintptr_t Start = 0;
    uintptr_t End = 0;
};

inline int FindPhdrCallback(struct dl_phdr_info* info, size_t, void* data) {
    if (!info || !info->dlpi_name || !info->dlpi_name[0]) return 0;
    PhdrMatchState* state = static_cast<PhdrMatchState*>(data);
    std::string name(info->dlpi_name);
    if (!ContainsIgnoreCase(name, state->Target)) return 0;

    uintptr_t minV = 0;
    uintptr_t maxV = 0;
    bool hasLoad = false;
    for (ElfW(Half) i = 0; i < info->dlpi_phnum; ++i) {
        if (info->dlpi_phdr[i].p_type != PT_LOAD) continue;
        uintptr_t segStart = static_cast<uintptr_t>(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
        uintptr_t segEnd = segStart + static_cast<uintptr_t>(info->dlpi_phdr[i].p_memsz);
        if (!hasLoad || segStart < minV) {
            minV = segStart;
            hasLoad = true;
        }
        if (segEnd > maxV) maxV = segEnd;
    }
    if (hasLoad && maxV > minV) {
        size_t slash = name.find_last_of('/');
        std::string base = (slash != std::string::npos) ? name.substr(slash + 1) : name;
        size_t bang = base.find_last_of('!');
        if (bang != std::string::npos) base = base.substr(bang + 1);
        state->Found = true;
        state->MatchedName = base;
        state->Start = minV;
        state->End = maxV;
        return 1;
    }
    return 0;
}

inline uintptr_t GetModuleBase(const char* LibraryName = Memory.TargetProcess.c_str()) {
    if (!LibraryName || !*LibraryName) return 0;
    auto maps = ParseProcMaps();
    for (const auto& r : maps) {
        if (ContainsIgnoreCase(r.Path, LibraryName)) {
            return r.Start;
        }
    }
    return 0;
}

inline uintptr_t GetModuleEnd(const char* LibraryName = Memory.TargetProcess.c_str()) {
    if (!LibraryName || !*LibraryName) return 0;
    auto maps = ParseProcMaps();
    uintptr_t endAddress = 0;
    for (const auto& r : maps) {
        if (ContainsIgnoreCase(r.Path, LibraryName) && r.End > endAddress) {
            endAddress = r.End;
        }
    }
    return endAddress;
}

inline bool DetectUnrealLibrary() {
    RefreshReadableMaps();
    auto maps = ParseProcMaps();

    const char* candidates[] = { "libUnreal.so", "libUE4.so", "libunreal", "libue4" };
    for (const char* libName : candidates) {
        uintptr_t minStart = 0;
        uintptr_t maxEnd = 0;
        std::string matchedFullPath;
        for (const auto& r : maps) {
            if (ContainsIgnoreCase(r.Path, libName)) {
                if (minStart == 0 || r.Start < minStart) minStart = r.Start;
                if (r.End > maxEnd) maxEnd = r.End;
                if (matchedFullPath.empty()) matchedFullPath = r.Path;
            }
        }
        if (minStart != 0 && maxEnd > minStart) {
            size_t slash = matchedFullPath.find_last_of('/');
            std::string base = (slash != std::string::npos) ? matchedFullPath.substr(slash + 1) : matchedFullPath;
            size_t bang = base.find_last_of('!');
            if (bang != std::string::npos) base = base.substr(bang + 1);
            if (base.empty()) base = libName;

            PhdrMatchState st;
            st.Target = libName;
            dl_iterate_phdr(FindPhdrCallback, &st);
            if (st.Found && st.End > maxEnd && st.Start == minStart) {
                maxEnd = st.End;
            }

            Memory.TargetProcess = base;
            Memory.ModuleBase = minStart;
            Memory.ModuleEnd = maxEnd;
            Memory.ModuleSize = static_cast<size_t>(maxEnd - minStart);
            return true;
        }
    }

    for (const char* needle : candidates) {
        PhdrMatchState st;
        st.Target = needle;
        dl_iterate_phdr(FindPhdrCallback, &st);
        if (st.Found) {
            Memory.TargetProcess = st.MatchedName;
            Memory.ModuleBase = st.Start;
            Memory.ModuleEnd = st.End;
            Memory.ModuleSize = static_cast<size_t>(st.End - st.Start);
            return true;
        }
    }

    Offsets::LastError = "Unreal library not found";
    return false;
}

inline bool isLibraryLoaded(const char* LibraryName = Memory.TargetProcess.c_str()) {
    if (LibraryName && *LibraryName) {
        if (GetModuleBase(LibraryName) != 0) return true;
        PhdrMatchState st;
        st.Target = LibraryName;
        dl_iterate_phdr(FindPhdrCallback, &st);
        return st.Found;
    }
    return DetectUnrealLibrary();
}

inline bool ReadBytes(uintptr_t address, void* outBuffer, size_t size) {
    if (!outBuffer || size == 0 || !IsCanonicalUserAddress(address)) {
        return false;
    }
    if (g_CustomReadMemory != nullptr) {
        return g_CustomReadMemory(address, outBuffer, size);
    }
    if (!IsReadableAddress(address, size)) {
        return false;
    }
    std::memcpy(outBuffer, reinterpret_cast<const void*>(StripArmTbiTag(address)), size);
    return true;
}

inline bool ReadBytesPartial(uintptr_t address, void* outBuffer, size_t size, size_t* outBytesRead = nullptr) {
    if (!outBuffer || size == 0 || !IsCanonicalUserAddress(address)) {
        return false;
    }
    if (g_CustomReadMemory != nullptr) {
        if (g_CustomReadMemory(address, outBuffer, size)) {
            if (outBytesRead) *outBytesRead = size;
            return true;
        }
        return false;
    }
    if (IsReadableAddress(address, size)) {
        std::memcpy(outBuffer, reinterpret_cast<const void*>(StripArmTbiTag(address)), size);
        if (outBytesRead) *outBytesRead = size;
        return true;
    }
    size_t read = 0;
    uint8_t* dst = static_cast<uint8_t*>(outBuffer);
    uintptr_t src = StripArmTbiTag(address);
    while (read < size) {
        size_t chunk = (std::min)(size_t(0x1000), size - read);
        if (!IsReadableAddress(src + read, chunk)) break;
        std::memcpy(dst + read, reinterpret_cast<const void*>(src + read), chunk);
        read += chunk;
    }
    if (outBytesRead) *outBytesRead = read;
    return read > 0;
}

template <typename T>
inline T Read(uintptr_t address) {
    T buffer{};
    if (!IsCanonicalUserAddress(address)) return buffer;
    if (g_CustomReadMemory != nullptr) {
        g_CustomReadMemory(address, &buffer, sizeof(T));
        return buffer;
    }
    if (!IsReadableAddress(address, sizeof(T))) return buffer;
    std::memcpy(&buffer, reinterpret_cast<const void*>(StripArmTbiTag(address)), sizeof(T));
    return buffer;
}

template<typename T>
inline std::vector<T> ReadArray(uintptr_t address, size_t count) {
    if (count == 0) return {};
    std::vector<T> data(count);
    if (!ReadBytes(address, data.data(), count * sizeof(T))) {
        data.clear();
    }
    return data;
}

inline std::string ReadString(uintptr_t address, size_t maxSize = 100) {
    if (maxSize == 0 || !IsCanonicalUserAddress(address)) return "";
    if (maxSize < 128) {
        char buf[128]{};
        size_t readLen = 0;
        if (!ReadBytesPartial(address, buf, maxSize, &readLen)) {
            return "";
        }
        buf[readLen] = '\0';
        return std::string(buf);
    }
    std::vector<char> data(maxSize + 1, '\0');
    size_t readLen = 0;
    if (!ReadBytesPartial(address, data.data(), maxSize, &readLen)) {
        return "";
    }
    data[readLen] = '\0';
    return std::string(data.data());
}

inline std::string ReadStringNew(uintptr_t address, size_t size = 100) {
    if (size == 0 || !IsCanonicalUserAddress(address)) return "";
    std::string name(size, '\0');
    if (!ReadBytes(address, name.data(), size)) {
        return "";
    }
    return name;
}

inline std::string DecryptXorCypher(std::string Input, int size = 0) {
    if (size == 0) size = static_cast<int>(Input.size());
    std::string Output = Input;

    for (int i = 0; i < size; i++)
        Output[i] = Input[i] ^ size;

    return Output;
}
