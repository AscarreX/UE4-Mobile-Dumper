//
// Created by Ascarre on 03-12-2026.
//

#pragma once

#include "GUObjects.h"

struct UObject {
    static int32_t getInternalIndex(uintptr_t object) {
        return Read<int32_t>(object + Offsets::UObjectToInternalIndex);
    }

    static uintptr_t getClassPrivate(uintptr_t object) {
        return Read<uintptr_t>(object + Offsets::UObjectToClassPrivate);
    }

    static uint32_t getNameIndex(uintptr_t object) {
        return Read<uint32_t>(object + Offsets::UObjectToFNameIndex);
    }

    static uintptr_t getOuterPrivate(uintptr_t object) {
        return Read<uintptr_t>(object + Offsets::UObjectToOuterPrivate);
    }

    static std::string getName(uintptr_t object) {
        if (!IsCanonicalUserAddress(object)) return "None";
        return GetNameFromFName(getNameIndex(object));
    }

    static std::string getClassName(uintptr_t object) {
        uintptr_t cls = getClassPrivate(object);
        if (!IsCanonicalUserAddress(cls)) return "None";
        return getName(cls);
    }

    static bool isValid(uintptr_t object) {
        return IsCanonicalUserAddress(object) && IsCanonicalUserAddress(getClassPrivate(object));
    }

    static uintptr_t getPackageObject(uintptr_t object) {
        uintptr_t package = 0;
        for (uintptr_t outer = getOuterPrivate(object); IsCanonicalUserAddress(outer); outer = getOuterPrivate(outer)) {
            package = outer;
        }
        return package;
    }

    static std::string getFullName(uintptr_t object) {
        if (!isValid(object))
            return "Invalid";
        std::string temp;
        for (auto outer = getOuterPrivate(object); IsCanonicalUserAddress(outer); outer = getOuterPrivate(outer)) {
            temp = getName(outer) + "." + temp;
        }
        uintptr_t objectClass = getClassPrivate(object);
        std::string name = getName(objectClass) + " " + temp + getName(object);
        return name;
    }

    static bool IsA(uintptr_t object, uintptr_t cmpClass) {
        uintptr_t klass = getClassPrivate(object);
        while (IsCanonicalUserAddress(klass)) {
            if (klass == cmpClass)
                return true;
            klass = Read<uintptr_t>(klass + Offsets::UStructToSuperStruct);
        }
        return false;
    }
};

struct UField {
    static uintptr_t getNext(uintptr_t field) {
        return Read<uintptr_t>(field + Offsets::UFieldToNext);
    }
};

struct FField {
    static std::string getName(uintptr_t fField) {
        if (!IsCanonicalUserAddress(fField)) return "None";
        return GetNameFromFName(Read<uint32_t>(fField + Offsets::FFieldToName));
    }

    static uintptr_t getClass(uintptr_t fField) {
        return Read<uintptr_t>(fField + Offsets::FFieldToClass);
    }

    static std::string getClassName(uintptr_t fField) {
        uintptr_t fClass = getClass(fField);
        if (!IsCanonicalUserAddress(fClass)) return "None";
        return GetNameFromFName(Read<uint32_t>(fClass + Offsets::FFieldClassToName));
    }

    static uintptr_t getNext(uintptr_t fField) {
        return Read<uintptr_t>(fField + Offsets::FFieldToNext);
    }
};

struct UStruct {
    static uintptr_t getSuperClass(uintptr_t structz) {
        return Read<uintptr_t>(structz + Offsets::UStructToSuperStruct);
    }

    static uintptr_t getChildren(uintptr_t structz) {
        return Read<uintptr_t>(structz + Offsets::UStructToChildren);
    }

    static uintptr_t getChildProperties(uintptr_t structz) {
        return Read<uintptr_t>(structz + Offsets::UStructToChildProperties);
    }

    static int32_t getPropertiesSize(uintptr_t structz) {
        return Read<int32_t>(structz + Offsets::UStructToSize);
    }

    static int32_t getMinAlignment(uintptr_t structz) {
        return Read<int32_t>(structz + Offsets::UStructToMinAlignment);
    }

    static bool isChildOf(uintptr_t structz, uintptr_t targetSuper) {
        uintptr_t cur = structz;
        while (IsCanonicalUserAddress(cur)) {
            if (cur == targetSuper) return true;
            cur = getSuperClass(cur);
        }
        return false;
    }

    static std::string getStructClassPath(uintptr_t clazz) {
        std::string classname = UObject::getName(clazz);

        uintptr_t superclass = getSuperClass(clazz);
        while (IsCanonicalUserAddress(superclass)) {
            classname += ".";
            classname += UObject::getName(superclass);
            superclass = getSuperClass(superclass);
        }

        return classname;
    }
};

struct UEnum {
    static std::vector<std::pair<std::string, int64_t>> getNames(uintptr_t enumObj) {
        std::vector<std::pair<std::string, int64_t>> result;
        if (!IsCanonicalUserAddress(enumObj)) return result;

        uintptr_t data = Read<uintptr_t>(enumObj + Offsets::UEnumToNames);
        int32_t count = Read<int32_t>(enumObj + Offsets::UEnumToNames + Offsets::PointerSize);
        if (!IsCanonicalUserAddress(data) || count <= 0 || count > 4096) return result;

        std::vector<uint8_t> buf(static_cast<size_t>(count) * Offsets::UEnumEntrySize);
        if (!ReadBytes(data, buf.data(), buf.size())) return result;

        result.reserve(static_cast<size_t>(count));
        for (int32_t i = 0; i < count; ++i) {
            size_t base = static_cast<size_t>(i) * Offsets::UEnumEntrySize;
            uint32_t nameIdx = 0;
            int64_t val = 0;
            std::memcpy(&nameIdx, buf.data() + base, sizeof(uint32_t));
            std::memcpy(&val, buf.data() + base + (Offsets::UEnumEntrySize - sizeof(int64_t)), sizeof(int64_t));
            result.emplace_back(GetNameFromFName(nameIdx), val);
        }
        return result;
    }
};

struct UFunction {
    static int32_t getFunctionFlags(uintptr_t func) {
        return Read<int32_t>(func + Offsets::UFunctionToFunctionFlags);
    }

    static uintptr_t getFunc(uintptr_t func) {
        return Read<uintptr_t>(func + Offsets::UFunctionToFunc);
    }
};

struct UProperty {
    static int32_t getElementSize(uintptr_t prop) {
        return Read<int32_t>(prop + Offsets::UPropertyToElementSize);
    }

    static uint64_t getPropertyFlags(uintptr_t prop) {
        return Read<uint64_t>(prop + Offsets::UPropertyToPropertyFlags);
    }

    static int32_t getOffset(uintptr_t prop) {
        return Read<int32_t>(prop + Offsets::UPropertyToOffsetInternal);
    }
};

struct UBoolProperty {
    static uint8_t getByteOffset(uintptr_t prop) {
        return Read<uint8_t>(prop + Offsets::UBoolPropertyToByteOffset);
    }

    static uint8_t getByteMask(uintptr_t prop) {
        return Read<uint8_t>(prop + Offsets::UBoolPropertyToByteMask);
    }

    static uint8_t getFieldMask(uintptr_t prop) {
        return Read<uint8_t>(prop + Offsets::UBoolPropertyToFieldMask);
    }
};

struct UObjectProperty {
    static uintptr_t getPropertyClass(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UObjectPropertyToPropertyClass);
    }
};

struct UClassProperty {
    static uintptr_t getMetaClass(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UClassPropertyToMetaClass);
    }
};

struct UInterfaceProperty {
    static uintptr_t getInterfaceClass(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UInterfacePropertyToUInterface);
    }
};

struct UArrayProperty {
    static uintptr_t getInner(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UArrayPropertyToInnerProperty);
    }
};

struct UMapProperty {
    static uintptr_t getKeyProp(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UMapPropertyToKeyProp);
    }

    static uintptr_t getValueProp(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UMapPropertyToValueProp);
    }
};

struct USetProperty {
    static uintptr_t getElementProp(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::USetPropertyToElementProp);
    }
};

struct UStructProperty {
    static uintptr_t getStruct(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UStructPropertyToStruct);
    }
};

struct UEnumProperty {
    static uintptr_t getUnderlyingProp(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UEnumPropertyToUnderlyingProp);
    }

    static uintptr_t getEnum(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UEnumPropertyToEnum);
    }
};

struct UByteProperty {
    static uintptr_t getEnum(uintptr_t prop) {
        return Read<uintptr_t>(prop + Offsets::UBytePropertyToEnum);
    }
};
