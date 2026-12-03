//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include "FNames.h"

inline int32_t GetObjectCount() {
    if (Offsets::isChunkedObjArray) {
        return Read<int32_t>((Memory.ModuleBase + Offsets::GUObjectArray) + Offsets::FUObjectArrayToTUObjectArray + Offsets::TUObjectArrayToNumElements);
    }
    if (Offsets::isObjectsDereferencing) {
        return Read<int32_t>(Read<uintptr_t>(Memory.ModuleBase + Offsets::GUObjectArray) + Offsets::FUObjectArrayToTUObjectArray + Offsets::TUObjectArrayToNumElements);
    }
    return Read<int32_t>((Memory.ModuleBase + Offsets::GUObjectArray) + Offsets::FUObjectArrayToTUObjectArray + Offsets::TUObjectArrayToNumElements);
}

inline uintptr_t GetUObjectFromID(uint32_t index) {
    if (Offsets::isChunkedObjArray) {
        uintptr_t TUObjectArray = Read<uintptr_t>(Memory.ModuleBase + Offsets::GUObjectArray + Offsets::FUObjectArrayToTUObjectArray);
        if (!IsCanonicalUserAddress(TUObjectArray)) return 0;

        uint32_t chunkIdx = index / Offsets::TUObjectArrayChunkSize;
        uint32_t elemIdx = index % Offsets::TUObjectArrayChunkSize;
        uintptr_t Chunk = Read<uintptr_t>(TUObjectArray + (static_cast<uintptr_t>(chunkIdx) * Offsets::PointerSize));
        if (!IsCanonicalUserAddress(Chunk)) return 0;

        return Read<uintptr_t>(Chunk + Offsets::FUObjectItemPadd + (static_cast<uintptr_t>(elemIdx) * Offsets::FUObjectItemSize));
    }

    uintptr_t FUObjectArray = Offsets::isObjectsDereferencing
        ? Read<uintptr_t>(Memory.ModuleBase + Offsets::GUObjectArray)
        : (Memory.ModuleBase + Offsets::GUObjectArray);
    if (!IsCanonicalUserAddress(FUObjectArray)) return 0;

    uintptr_t TUObjectArray = Read<uintptr_t>(FUObjectArray + Offsets::FUObjectArrayToTUObjectArray);
    if (!IsCanonicalUserAddress(TUObjectArray)) return 0;

    return Read<uintptr_t>(TUObjectArray + (static_cast<uintptr_t>(index) * Offsets::FUObjectItemSize) + Offsets::FUObjectItemPadd);
}

inline std::vector<uintptr_t> ReadAllObjectsBulk() {
    std::vector<uintptr_t> objects;
    int32_t count = GetObjectCount();
    if (count <= 0 || count > 2000000) {
        return objects;
    }

    if (!Offsets::isChunkedObjArray) {
        uintptr_t FUObjectArray = Offsets::isObjectsDereferencing
            ? Read<uintptr_t>(Memory.ModuleBase + Offsets::GUObjectArray)
            : (Memory.ModuleBase + Offsets::GUObjectArray);
        uintptr_t TUObjectArray = IsCanonicalUserAddress(FUObjectArray)
            ? Read<uintptr_t>(FUObjectArray + Offsets::FUObjectArrayToTUObjectArray)
            : 0;
        if (!IsCanonicalUserAddress(TUObjectArray)) return objects;

        size_t totalBytes = static_cast<size_t>(count) * Offsets::FUObjectItemSize;
        std::vector<uint8_t> raw(totalBytes);
        if (!ReadBytes(TUObjectArray, raw.data(), totalBytes)) return objects;

        objects.resize(static_cast<size_t>(count), 0);
        for (int32_t i = 0; i < count; ++i) {
            size_t off = static_cast<size_t>(i) * Offsets::FUObjectItemSize + Offsets::FUObjectItemPadd;
            if (off + sizeof(uintptr_t) <= raw.size()) {
                std::memcpy(&objects[i], raw.data() + off, sizeof(uintptr_t));
            }
        }
        return objects;
    }

    uintptr_t TUObjectArray = Read<uintptr_t>(Memory.ModuleBase + Offsets::GUObjectArray + Offsets::FUObjectArrayToTUObjectArray);
    if (!IsCanonicalUserAddress(TUObjectArray)) return objects;

    uint32_t chunkSize = Offsets::TUObjectArrayChunkSize;
    uint32_t numChunks = (static_cast<uint32_t>(count) + chunkSize - 1) / chunkSize;
    std::vector<uintptr_t> chunkPtrs = ReadArray<uintptr_t>(TUObjectArray, numChunks);
    if (chunkPtrs.empty()) return objects;

    objects.resize(static_cast<size_t>(count), 0);
    std::vector<uint8_t> chunkBuf;

    for (uint32_t c = 0; c < numChunks; ++c) {
        if (!IsCanonicalUserAddress(chunkPtrs[c])) continue;
        uint32_t startIdx = c * chunkSize;
        uint32_t itemsInChunk = std::min<uint32_t>(chunkSize, static_cast<uint32_t>(count) - startIdx);
        size_t byteLen = static_cast<size_t>(itemsInChunk) * Offsets::FUObjectItemSize;
        chunkBuf.resize(byteLen);
        if (!ReadBytes(chunkPtrs[c], chunkBuf.data(), byteLen)) continue;

        for (uint32_t j = 0; j < itemsInChunk; ++j) {
            uintptr_t objPtr = 0;
            size_t off = static_cast<size_t>(j) * Offsets::FUObjectItemSize + Offsets::FUObjectItemPadd;
            if (off + sizeof(uintptr_t) <= chunkBuf.size()) {
                std::memcpy(&objPtr, chunkBuf.data() + off, sizeof(uintptr_t));
            }
            objects[startIdx + j] = objPtr;
        }
    }
    return objects;
}
