//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include "Includes.h"

inline bool isFastDump = false;
inline bool isRebuiltLibDump = false;

namespace Offsets {
    inline uintptr_t PointerSize = sizeof(void*);

    inline bool isUE423 = true;
    inline bool isChunkedObjArray = true;
    inline bool useFField = true;
    inline bool isDereferencing = false;
    inline bool isObjectsDereferencing = false;
    inline bool isXorDecrypt = false;
    inline bool isCasePreservingName = false;
    inline std::string LastError;

    inline uintptr_t GWorld = 0x0;
    inline uintptr_t GNames = 0x0;
    inline uintptr_t GUObjectArray = 0x0;

    inline uintptr_t TNameEntryToNameString = 0x10;

    inline uintptr_t GNamesToFNamePool = 0x0;
    inline uintptr_t FNamePoolToCurrentBlock = 0x8;
    inline uintptr_t FNamePoolToCurrentByteCursor = 0xC;
    inline uintptr_t FNamePoolToBlocks = 0x10;
    inline uintptr_t FNameStride = 0x2;

    inline uintptr_t FNameEntryHeader = 0x0;
    inline uintptr_t FNameEntryToLenBit = 0x6;
    inline uintptr_t FNameEntryToString = 0x2;
    inline uintptr_t FNameSize = 0x8;

    inline uintptr_t FUObjectArrayToTUObjectArray = 0x10;
    inline uintptr_t FUObjectItemPadd = 0x0;
    inline uintptr_t FUObjectItemSize = 0x18;

    inline uintptr_t TUObjectArrayToMaxElements = 0x10;
    inline uintptr_t TUObjectArrayToNumElements = 0x14;
    inline uintptr_t TUObjectArrayToMaxChunks = 0x18;
    inline uintptr_t TUObjectArrayToNumChunks = 0x1C;
    inline uint32_t TUObjectArrayChunkSize = 0x10000;

    inline uintptr_t UObjectToInternalIndex = 0xC;
    inline uintptr_t UObjectToClassPrivate = 0x10;
    inline uintptr_t UObjectToFNameIndex = UObjectToClassPrivate + PointerSize;
    inline uintptr_t UObjectToOuterPrivate = UObjectToFNameIndex + PointerSize;

    inline uintptr_t FFieldToClass = 0x8;
    inline uintptr_t FFieldToNext = 0x20;
    inline uintptr_t FFieldToName = 0x28;
    inline uintptr_t FFieldClassToName = 0x0;

    inline uintptr_t UFieldToNext = 0x28;

    inline uintptr_t UStructToSuperStruct = 0x40;
    inline uintptr_t UStructToChildren = UStructToSuperStruct + PointerSize;
    inline uintptr_t UStructToChildProperties = 0x50;
    inline uintptr_t UStructToSize = 0x58;
    inline uintptr_t UStructToMinAlignment = 0x5C;

    inline uintptr_t UEnumToNames = 0x40;
    inline uintptr_t UEnumEntrySize = 0x10;

    inline uintptr_t UFunctionToFunctionFlags = 0xB0;
    inline uintptr_t UFunctionToFunc = UFunctionToFunctionFlags + UFieldToNext;

    inline uintptr_t UPropertyToElementSize = 0x3C;
    inline uintptr_t UPropertyToPropertyFlags = UPropertyToElementSize + 0x4;
    inline uintptr_t UPropertyToOffsetInternal = 0x4C;

    inline uintptr_t UBoolPropertyToFieldSize = 0x78;
    inline uintptr_t UBoolPropertyToByteOffset = UBoolPropertyToFieldSize + 0x1;
    inline uintptr_t UBoolPropertyToByteMask = UBoolPropertyToByteOffset + 0x1;
    inline uintptr_t UBoolPropertyToFieldMask = UBoolPropertyToByteMask + 0x1;

    inline uintptr_t UObjectPropertyToPropertyClass = UBoolPropertyToFieldSize;

    inline uintptr_t UMapPropertyToKeyProp = UBoolPropertyToFieldSize;
    inline uintptr_t UMapPropertyToValueProp = UMapPropertyToKeyProp + PointerSize;

    inline uintptr_t USetPropertyToElementProp = UBoolPropertyToFieldSize;

    inline uintptr_t UStructPropertyToStruct = UBoolPropertyToFieldSize;

    inline uintptr_t UArrayPropertyToInnerProperty = UBoolPropertyToFieldSize;

    inline uintptr_t UClassPropertyToMetaClass = UBoolPropertyToFieldSize + PointerSize;

    inline uintptr_t UInterfacePropertyToUInterface = UBoolPropertyToFieldSize;

    inline uintptr_t UEnumPropertyToUnderlyingProp = UBoolPropertyToFieldSize;
    inline uintptr_t UEnumPropertyToEnum = UBoolPropertyToFieldSize + PointerSize;
    inline uintptr_t UBytePropertyToEnum = UBoolPropertyToFieldSize;

    inline uintptr_t UWorldToPersistentLevel = 0x30;

    inline uintptr_t ULevelToAActors = 0x98;
    inline uintptr_t ULevelToAActorsCount = ULevelToAActors + PointerSize;

    inline int32_t ProcessEventIdx = -1;
    inline uintptr_t ProcessEventAddress = 0x0;

    inline void SyncBoolPropertyDerivedOffsets() {
        UBoolPropertyToByteOffset = UBoolPropertyToFieldSize + 0x1;
        UBoolPropertyToByteMask = UBoolPropertyToByteOffset + 0x1;
        UBoolPropertyToFieldMask = UBoolPropertyToByteMask + 0x1;
    }

    inline void ResetDefaults() {
        PointerSize = sizeof(void*);
        isUE423 = true;
        isChunkedObjArray = true;
        useFField = true;
        isDereferencing = false;
        isObjectsDereferencing = false;
        isXorDecrypt = false;
        isCasePreservingName = false;
        LastError.clear();

        GWorld = 0x0;
        GNames = 0x0;
        GUObjectArray = 0x0;

        TNameEntryToNameString = 0x10;

        GNamesToFNamePool = 0x0;
        FNamePoolToCurrentBlock = 0x8;
        FNamePoolToCurrentByteCursor = 0xC;
        FNamePoolToBlocks = 0x10;
        FNameStride = 0x2;

        FNameEntryHeader = 0x0;
        FNameEntryToLenBit = 0x6;
        FNameEntryToString = 0x2;
        FNameSize = 0x8;

        FUObjectArrayToTUObjectArray = 0x10;
        FUObjectItemPadd = 0x0;
        FUObjectItemSize = (PointerSize == 8) ? 0x18 : 0x10;

        TUObjectArrayToMaxElements = PointerSize * 2;
        TUObjectArrayToNumElements = PointerSize * 2 + 4;
        TUObjectArrayToMaxChunks = PointerSize * 2 + 8;
        TUObjectArrayToNumChunks = PointerSize * 2 + 12;
        TUObjectArrayChunkSize = 0x10000;

        UObjectToInternalIndex = (PointerSize == 8) ? 0xC : 0x8;
        UObjectToClassPrivate = (PointerSize == 8) ? 0x10 : 0xC;
        UObjectToFNameIndex = UObjectToClassPrivate + PointerSize;
        UObjectToOuterPrivate = UObjectToFNameIndex + 8;

        FFieldToClass = PointerSize;
        FFieldToNext = (PointerSize == 8) ? 0x20 : 0x10;
        FFieldToName = FFieldToNext + PointerSize;
        FFieldClassToName = 0x0;

        UFieldToNext = (PointerSize == 8) ? 0x28 : 0x1C;

        UStructToSuperStruct = (PointerSize == 8) ? 0x40 : 0x28;
        UStructToChildren = UStructToSuperStruct + PointerSize;
        UStructToChildProperties = UStructToChildren + PointerSize;
        UStructToSize = UStructToChildProperties + PointerSize;
        UStructToMinAlignment = UStructToSize + 4;

        UEnumToNames = (PointerSize == 8) ? 0x40 : 0x2C;
        UEnumEntrySize = 0x10;

        UFunctionToFunctionFlags = (PointerSize == 8) ? 0xB0 : 0x6C;
        UFunctionToFunc = UFunctionToFunctionFlags + UFieldToNext;

        UPropertyToElementSize = (PointerSize == 8) ? 0x3C : 0x24;
        UPropertyToPropertyFlags = UPropertyToElementSize + 0x4;
        UPropertyToOffsetInternal = (PointerSize == 8) ? 0x4C : 0x34;

        UBoolPropertyToFieldSize = (PointerSize == 8) ? 0x78 : 0x4C;
        SyncBoolPropertyDerivedOffsets();

        UObjectPropertyToPropertyClass = UBoolPropertyToFieldSize;
        UMapPropertyToKeyProp = UBoolPropertyToFieldSize;
        UMapPropertyToValueProp = UMapPropertyToKeyProp + PointerSize;
        USetPropertyToElementProp = UBoolPropertyToFieldSize;
        UStructPropertyToStruct = UBoolPropertyToFieldSize;
        UArrayPropertyToInnerProperty = UBoolPropertyToFieldSize;
        UClassPropertyToMetaClass = UBoolPropertyToFieldSize + PointerSize;
        UInterfacePropertyToUInterface = UBoolPropertyToFieldSize;
        UEnumPropertyToUnderlyingProp = UBoolPropertyToFieldSize;
        UEnumPropertyToEnum = UBoolPropertyToFieldSize + PointerSize;
        UBytePropertyToEnum = UBoolPropertyToFieldSize;

        UWorldToPersistentLevel = 0x30;
        ULevelToAActors = 0x98;
        ULevelToAActorsCount = ULevelToAActors + PointerSize;

        ProcessEventIdx = -1;
        ProcessEventAddress = 0x0;
    }
}
