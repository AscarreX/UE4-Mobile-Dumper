#define _CRT_SECURE_NO_WARNINGS
#include "fix.h"
#include "elf.h"

#include <algorithm>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#ifndef EM_386
#define EM_386 3
#endif
#ifndef EM_ARM
#define EM_ARM 40
#endif
#ifndef EM_X86_64
#define EM_X86_64 62
#endif
#ifndef EM_AARCH64
#define EM_AARCH64 183
#endif

#ifndef R_386_JMP_SLOT
#define R_386_JMP_SLOT 7
#endif
#ifndef R_386_RELATIVE
#define R_386_RELATIVE 8
#endif
#ifndef R_ARM_JUMP_SLOT
#define R_ARM_JUMP_SLOT 22
#endif
#ifndef R_ARM_RELATIVE
#define R_ARM_RELATIVE 23
#endif
#ifndef R_X86_64_JUMP_SLOT
#define R_X86_64_JUMP_SLOT 7
#endif
#ifndef R_X86_64_RELATIVE
#define R_X86_64_RELATIVE 8
#endif
#ifndef R_AARCH64_JUMP_SLOT
#define R_AARCH64_JUMP_SLOT 1026
#endif
#ifndef R_AARCH64_RELATIVE
#define R_AARCH64_RELATIVE 1027
#endif

#ifndef PT_GNU_EH_FRAME
#define PT_GNU_EH_FRAME 0x6474e550
#endif
#ifndef PT_GNU_RELRO
#define PT_GNU_RELRO 0x6474e552
#endif
#ifndef PT_ARM_EXIDX
#define PT_ARM_EXIDX 0x70000001
#endif

#ifndef DT_INIT
#define DT_INIT 12
#endif
#ifndef DT_FINI
#define DT_FINI 13
#endif
#ifndef DT_INIT_ARRAY
#define DT_INIT_ARRAY 25
#endif
#ifndef DT_FINI_ARRAY
#define DT_FINI_ARRAY 26
#endif
#ifndef DT_INIT_ARRAYSZ
#define DT_INIT_ARRAYSZ 27
#endif
#ifndef DT_FINI_ARRAYSZ
#define DT_FINI_ARRAYSZ 28
#endif
#ifndef DT_PREINIT_ARRAY
#define DT_PREINIT_ARRAY 32
#endif
#ifndef DT_PREINIT_ARRAYSZ
#define DT_PREINIT_ARRAYSZ 33
#endif
#ifndef DT_RELRSZ
#define DT_RELRSZ 35
#endif
#ifndef DT_RELR
#define DT_RELR 36
#endif
#ifndef DT_RELRENT
#define DT_RELRENT 37
#endif
#ifndef DT_ANDROID_REL
#define DT_ANDROID_REL 0x6000000f
#endif
#ifndef DT_ANDROID_RELSZ
#define DT_ANDROID_RELSZ 0x60000010
#endif
#ifndef DT_ANDROID_RELA
#define DT_ANDROID_RELA 0x60000011
#endif
#ifndef DT_ANDROID_RELASZ
#define DT_ANDROID_RELASZ 0x60000012
#endif
#ifndef DT_GNU_HASH
#define DT_GNU_HASH 0x6ffffef5
#endif
#ifndef DT_VERSYM
#define DT_VERSYM 0x6ffffff0
#endif
#ifndef DT_VERDEF
#define DT_VERDEF 0x6ffffffc
#endif
#ifndef DT_VERNEED
#define DT_VERNEED 0x6ffffffe
#endif

#ifndef SHT_RELR
#define SHT_RELR 19
#endif
#ifndef SHT_GNU_HASH
#define SHT_GNU_HASH 0x6ffffff6
#endif
#ifndef SHT_INIT_ARRAY
#define SHT_INIT_ARRAY 14
#endif
#ifndef SHT_FINI_ARRAY
#define SHT_FINI_ARRAY 15
#endif
#ifndef SHT_PREINIT_ARRAY
#define SHT_PREINIT_ARRAY 16
#endif

static inline bool InBounds(uint64_t off, uint64_t size, size_t bufSize) {
    if (off > bufSize) return false;
    return size <= (static_cast<uint64_t>(bufSize) - off);
}

static inline uint64_t AlignUp(uint64_t val, uint64_t align) {
    if (align <= 1) return val;
    return (val + align - 1) & ~(align - 1);
}

static inline uint64_t AlignDown(uint64_t val, uint64_t align) {
    if (align <= 1) return val;
    return val & ~(align - 1);
}

static inline uint64_t NormalizeAddr(uint64_t addr, uint64_t loadBias, uint64_t ptrbase, uint64_t maxSpan) {
    if (addr == 0) return 0;
    if (ptrbase != 0 && addr >= ptrbase && addr <= ptrbase + maxSpan) {
        return addr - ptrbase;
    }
    if (loadBias != 0 && addr >= loadBias && addr <= loadBias + maxSpan) {
        return addr - loadBias;
    }
    return addr;
}

static inline bool IsRelativeReloc(uint16_t machine, uint32_t rType) {
    switch (machine) {
        case EM_AARCH64: return rType == R_AARCH64_RELATIVE;
        case EM_ARM:     return rType == R_ARM_RELATIVE;
        case EM_X86_64:  return rType == R_X86_64_RELATIVE;
        case EM_386:     return rType == R_386_RELATIVE;
        default:         return false;
    }
}

static inline bool IsAddrBasedReloc(uint16_t machine, uint32_t rType) {
    switch (machine) {
        case EM_AARCH64: return rType == R_AARCH64_RELATIVE || rType == R_AARCH64_JUMP_SLOT;
        case EM_ARM:     return rType == R_ARM_RELATIVE || rType == R_ARM_JUMP_SLOT;
        case EM_X86_64:  return rType == R_X86_64_RELATIVE || rType == R_X86_64_JUMP_SLOT;
        case EM_386:     return rType == R_386_RELATIVE || rType == R_386_JMP_SLOT;
        default:         return false;
    }
}

template <typename Elf_Addr_Type>
static inline void UnrebaseSlot(uint8_t* buffer, size_t bufSize, uint64_t rvaOff, uint64_t ptrbase, uint64_t loadBias, uint64_t maxSpan, bool hasAddend, int64_t addend) {
    if (!InBounds(rvaOff, sizeof(Elf_Addr_Type), bufSize)) return;
    Elf_Addr_Type* slot = reinterpret_cast<Elf_Addr_Type*>(buffer + rvaOff);
    Elf_Addr_Type cur = *slot;
    if (hasAddend) {
        *slot = static_cast<Elf_Addr_Type>(addend);
        return;
    }
    uint64_t cur64 = static_cast<uint64_t>(cur);
    if (ptrbase != 0 && cur64 >= ptrbase && cur64 <= ptrbase + maxSpan) {
        *slot = static_cast<Elf_Addr_Type>(cur64 - ptrbase);
    } else if (loadBias != 0 && cur64 >= loadBias && cur64 <= loadBias + maxSpan) {
        *slot = static_cast<Elf_Addr_Type>(cur64 - loadBias);
    }
}

static inline int64_t ReadSleb128(const uint8_t*& ptr, const uint8_t* end) {
    int64_t result = 0;
    unsigned shift = 0;
    uint8_t byte = 0;
    while (ptr < end) {
        byte = *ptr++;
        result |= static_cast<int64_t>(byte & 0x7f) << shift;
        shift += 7;
        if ((byte & 0x80) == 0) break;
        if (shift >= 63) break;
    }
    if (shift < 64 && (byte & 0x40) != 0) {
        result |= (~0ULL) << shift;
    }
    return result;
}

template <typename Elf_Addr_Type>
static void DecodeAndUnrebaseRelr(uint8_t* buffer, size_t bufSize, uint64_t relrOff, uint64_t relrSz, uint64_t ptrbase, uint64_t loadBias, uint64_t maxSpan) {
    if (relrOff == 0 || relrSz == 0 || !InBounds(relrOff, relrSz, bufSize)) return;
    const size_t entrySize = sizeof(Elf_Addr_Type);
    const size_t count = static_cast<size_t>(relrSz / entrySize);
    const Elf_Addr_Type* entries = reinterpret_cast<const Elf_Addr_Type*>(buffer + relrOff);
    const size_t bitsPerWord = entrySize * 8 - 1;

    uint64_t where = 0;
    for (size_t i = 0; i < count; ++i) {
        uint64_t entry = static_cast<uint64_t>(entries[i]);
        if ((entry & 1ULL) == 0) {
            uint64_t rva = NormalizeAddr(entry, loadBias, ptrbase, maxSpan);
            UnrebaseSlot<Elf_Addr_Type>(buffer, bufSize, rva, ptrbase, loadBias, maxSpan, false, 0);
            where = rva + entrySize;
        } else {
            uint64_t bitmap = entry >> 1;
            for (size_t b = 0; bitmap != 0 && b < bitsPerWord; ++b, bitmap >>= 1) {
                if (bitmap & 1ULL) {
                    UnrebaseSlot<Elf_Addr_Type>(buffer, bufSize, where + b * entrySize, ptrbase, loadBias, maxSpan, false, 0);
                }
            }
            where += bitsPerWord * entrySize;
        }
    }
}

template <typename Elf_Addr_Type>
static void DecodeAndUnrebaseAndroidPacked(uint8_t* buffer, size_t bufSize, uint64_t off, uint64_t sz, uint16_t machine, bool hasRelaTag, uint64_t ptrbase, uint64_t loadBias, uint64_t maxSpan) {
    if (off == 0 || sz < 4 || !InBounds(off, sz, bufSize)) return;
    const uint8_t* p = buffer + off;
    const uint8_t* end = p + sz;
    if (p[0] != 'A' || p[1] != 'P' || p[2] != 'S' || p[3] != '2') return;
    p += 4;

    int64_t remaining = ReadSleb128(p, end);
    uint64_t relOffset = static_cast<uint64_t>(ReadSleb128(p, end));
    int64_t addend = 0;

    while (remaining > 0 && p < end) {
        int64_t groupSize = ReadSleb128(p, end);
        if (groupSize <= 0 || groupSize > remaining) break;
        int64_t groupFlags = ReadSleb128(p, end);

        uint64_t groupOffsetDelta = 0;
        if (groupFlags & 2) {
            groupOffsetDelta = static_cast<uint64_t>(ReadSleb128(p, end));
        }

        int64_t groupInfo = 0;
        if (groupFlags & 1) {
            groupInfo = ReadSleb128(p, end);
        }

        bool hasAddend = (groupFlags & 8) != 0;
        if (hasAddend && (groupFlags & 4)) {
            addend += ReadSleb128(p, end);
        }

        for (int64_t i = 0; i < groupSize && p <= end; ++i) {
            if (groupFlags & 2) {
                relOffset += groupOffsetDelta;
            } else {
                relOffset += static_cast<uint64_t>(ReadSleb128(p, end));
            }
            int64_t info = (groupFlags & 1) ? groupInfo : ReadSleb128(p, end);
            if (hasAddend && !(groupFlags & 4)) {
                addend += ReadSleb128(p, end);
            }

            uint32_t rType = static_cast<uint32_t>(info & 0xffffffffULL);
            if (IsRelativeReloc(machine, rType)) {
                uint64_t rva = NormalizeAddr(relOffset, loadBias, ptrbase, maxSpan);
                UnrebaseSlot<Elf_Addr_Type>(buffer, bufSize, rva, ptrbase, loadBias, maxSpan, hasRelaTag && hasAddend, addend);
            }
        }
        remaining -= groupSize;
    }
}

template <typename Elf_Phdr_Type, typename Elf_Addr_Type>
static uint32_t GetSegmentFlags(const Elf_Phdr_Type* phdr, uint16_t phnum, uint64_t vaddr) {
    for (uint16_t i = 0; i < phnum; ++i) {
        if (phdr[i].p_type != PT_LOAD) continue;
        uint64_t start = static_cast<uint64_t>(phdr[i].p_vaddr);
        uint64_t end = start + static_cast<uint64_t>(phdr[i].p_memsz);
        if (vaddr >= start && vaddr < end) {
            return static_cast<uint32_t>(phdr[i].p_flags);
        }
    }
    return 0;
}

static inline bool MatchPltSignature(const uint8_t* buffer, size_t flen, uint64_t off, uint16_t machine) {
    if (!InBounds(off, 16, flen)) return false;
    const uint8_t* p = buffer + off;
    if (machine == EM_AARCH64) {
        uint32_t w0 = 0, w1 = 0;
        std::memcpy(&w0, p, 4);
        std::memcpy(&w1, p + 4, 4);
        return w0 == 0xA9BF7BF0U && ((w1 & 0x9F00001FU) == 0x90000010U);
    }
    if (machine == EM_ARM) {
        uint32_t w0 = 0;
        std::memcpy(&w0, p, 4);
        return w0 == 0xE52DE004U;
    }
    if (machine == EM_X86_64) {
        return p[0] == 0xFF && p[1] == 0x35 && p[6] == 0xFF && p[7] == 0x25;
    }
    if (machine == EM_386) {
        return p[0] == 0xFF && (p[1] == 0xB3 || p[1] == 0x35);
    }
    return false;
}

static uint64_t DecodeEhEncoded(const uint8_t*& p, const uint8_t* end, uint8_t enc, uint64_t baseAddr, uint64_t fieldOffset, bool& ok) {
    ok = false;
    if (enc == 0xFF || p >= end) return 0;
    uint8_t fmt = enc & 0x0FU;
    uint8_t app = enc & 0x70U;
    int64_t val = 0;
    switch (fmt) {
        case 0x03:
        case 0x0B: {
            if (p + 4 > end) return 0;
            int32_t v = 0;
            std::memcpy(&v, p, 4);
            p += 4;
            val = (fmt == 0x0B) ? static_cast<int64_t>(v) : static_cast<int64_t>(static_cast<uint32_t>(v));
            break;
        }
        case 0x04:
        case 0x0C: {
            if (p + 8 > end) return 0;
            int64_t v = 0;
            std::memcpy(&v, p, 8);
            p += 8;
            val = v;
            break;
        }
        default:
            return 0;
    }
    ok = true;
    switch (app) {
        case 0x00: return static_cast<uint64_t>(val);
        case 0x10: return static_cast<uint64_t>(static_cast<int64_t>(fieldOffset) + val);
        case 0x30: return static_cast<uint64_t>(static_cast<int64_t>(baseAddr) + val);
        default:   ok = false; return 0;
    }
}

static uint64_t FindMinTextPcFromEhFrameHdr(const uint8_t* buffer, size_t flen, uint64_t hdrOff, uint64_t hdrSize, uint64_t minBound, uint64_t maxBound) {
    if (hdrOff == 0 || hdrSize < 12 || !InBounds(hdrOff, hdrSize, flen)) return UINT64_MAX;
    const uint8_t* p = buffer + hdrOff;
    const uint8_t* end = p + hdrSize;
    if (p[0] != 1) return UINT64_MAX;
    uint8_t ehFramePtrEnc = p[1];
    uint8_t fdeCountEnc = p[2];
    uint8_t tableEnc = p[3];
    p += 4;

    bool ok = false;
    (void)DecodeEhEncoded(p, end, ehFramePtrEnc, hdrOff, hdrOff + static_cast<uint64_t>(p - (buffer + hdrOff)), ok);
    if (!ok) return UINT64_MAX;

    uint64_t fdeCount = DecodeEhEncoded(p, end, fdeCountEnc, hdrOff, hdrOff + static_cast<uint64_t>(p - (buffer + hdrOff)), ok);
    if (!ok || fdeCount == 0 || tableEnc == 0xFF) return UINT64_MAX;

    uint64_t minPc = UINT64_MAX;
    uint64_t limit = (std::min)(fdeCount, static_cast<uint64_t>(64));
    for (uint64_t i = 0; i < limit && p < end; ++i) {
        uint64_t pc = DecodeEhEncoded(p, end, tableEnc, hdrOff, hdrOff + static_cast<uint64_t>(p - (buffer + hdrOff)), ok);
        if (!ok) break;
        (void)DecodeEhEncoded(p, end, tableEnc, hdrOff, hdrOff + static_cast<uint64_t>(p - (buffer + hdrOff)), ok);
        if (!ok) break;
        if (pc >= minBound && pc < maxBound && pc < minPc) {
            minPc = pc;
        }
    }
    return minPc;
}

static uint64_t FindMinTextPcFromArmExidx(const uint8_t* buffer, size_t flen, uint64_t exidxOff, uint64_t exidxSize, uint64_t minBound, uint64_t maxBound) {
    if (exidxOff == 0 || exidxSize < 8 || !InBounds(exidxOff, exidxSize, flen)) return UINT64_MAX;
    size_t count = static_cast<size_t>(exidxSize / 8ULL);
    size_t limit = (std::min)(count, static_cast<size_t>(64));
    uint64_t minPc = UINT64_MAX;
    for (size_t i = 0; i < limit; ++i) {
        uint64_t entryOff = exidxOff + i * 8ULL;
        uint32_t w0 = 0;
        std::memcpy(&w0, buffer + entryOff, 4);
        int32_t prel31 = static_cast<int32_t>(w0 << 1) >> 1;
        uint64_t funcAddr = static_cast<uint64_t>(static_cast<int64_t>(entryOff) + prel31);
        if (funcAddr >= minBound && funcAddr < maxBound && funcAddr < minPc) {
            minPc = funcAddr;
        }
    }
    return minPc;
}

template <typename Elf_Shdr_Type>
struct SectionRecord {
    std::string name;
    Elf_Shdr_Type shdr{};
    int kind = 0;
};

enum SectionKind {
    SEC_NONE = 0,
    SEC_DYNSYM,
    SEC_DYNSTR,
    SEC_HASH,
    SEC_GNU_HASH,
    SEC_RELDYN,
    SEC_RELR,
    SEC_RELPLT,
    SEC_PLT,
    SEC_TEXT,
    SEC_ARMEXIDX,
    SEC_EH_FRAME_HDR,
    SEC_FINI_ARRAY,
    SEC_INIT_ARRAY,
    SEC_PREINIT_ARRAY,
    SEC_DYNAMIC,
    SEC_GOT,
    SEC_DATA,
    SEC_SHSTRTAB
};

template <typename Elf_Rel_Type, bool isElf32>
static void UnpackRelInfo(const Elf_Rel_Type& r, uint32_t& type, uint32_t& sym) {
    if constexpr (isElf32) {
        type = static_cast<uint32_t>(ELF32_R_TYPE(r.r_info));
        sym = static_cast<uint32_t>(ELF32_R_SYM(r.r_info));
    } else {
        type = static_cast<uint32_t>(ELF64_R_TYPE(r.r_info));
        sym = static_cast<uint32_t>(ELF64_R_SYM(r.r_info));
    }
}

template <typename Elf_Rel_Type, bool isElf32>
static void FixRelTable(uint8_t* buffer, size_t bufSize, uint64_t tableOff, uint64_t tableSz, uint64_t entSz, uint16_t machine, bool hasAddend, uint64_t loadBias, uint64_t ptrbase, uint64_t maxSpan) {
    if (tableOff == 0 || tableSz == 0 || entSz < sizeof(Elf_Rel_Type)) return;
    if (!InBounds(tableOff, tableSz, bufSize)) return;

    size_t count = static_cast<size_t>(tableSz / entSz);
    for (size_t i = 0; i < count; ++i) {
        Elf_Rel_Type* r = reinterpret_cast<Elf_Rel_Type*>(buffer + tableOff + i * entSz);
        uint64_t rva = NormalizeAddr(static_cast<uint64_t>(r->r_offset), loadBias, ptrbase, maxSpan);
        uint32_t rType = 0, rSym = 0;
        UnpackRelInfo<Elf_Rel_Type, isElf32>(*r, rType, rSym);
        (void)rSym;

        if (IsAddrBasedReloc(machine, rType) && r->r_offset != 0) {
            r->r_offset = static_cast<decltype(r->r_offset)>(rva);
        }
        if (IsRelativeReloc(machine, rType)) {
            int64_t addend = 0;
            if constexpr (isElf32) {
                if (hasAddend) {
                    const Elf32_Rela* ra = reinterpret_cast<const Elf32_Rela*>(r);
                    addend = static_cast<int64_t>(ra->r_addend);
                }
                UnrebaseSlot<Elf32_Addr>(buffer, bufSize, rva, ptrbase, loadBias, maxSpan, hasAddend, addend);
            } else {
                if (hasAddend) {
                    const Elf64_Rela* ra = reinterpret_cast<const Elf64_Rela*>(r);
                    addend = static_cast<int64_t>(ra->r_addend);
                }
                UnrebaseSlot<Elf64_Addr>(buffer, bufSize, rva, ptrbase, loadBias, maxSpan, hasAddend, addend);
            }
        }
    }
}

template <typename Elf_Ehdr_Type, typename Elf_Shdr_Type, typename Elf_Phdr_Type,
          typename Elf_Word_Type, typename Elf_Addr_Type, typename Elf_Sym_Type,
          typename Elf_Dyn_Type, bool isElf32>
static bool RebuildElf(std::vector<uint8_t>& fileBuf, FILE* fw, uint64_t ptrbase) {
    const size_t flen = fileBuf.size();
    if (flen < sizeof(Elf_Ehdr_Type)) return false;

    uint8_t* buffer = fileBuf.data();
    Elf_Ehdr_Type ehdr{};
    std::memcpy(&ehdr, buffer, sizeof(Elf_Ehdr_Type));

    const uint16_t machine = ehdr.e_machine;
    const uint64_t phOff = static_cast<uint64_t>(ehdr.e_phoff);
    const uint16_t phNum = ehdr.e_phnum;
    if (phNum == 0 || !InBounds(phOff, static_cast<uint64_t>(phNum) * sizeof(Elf_Phdr_Type), flen)) {
        return false;
    }

    Elf_Phdr_Type* phdr = reinterpret_cast<Elf_Phdr_Type*>(buffer + phOff);

    uint64_t firstLoadVaddr = 0;
    bool foundFirstLoad = false;
    uint64_t minLoadRaw = 0;
    uint64_t maxLoadRawEnd = 0;

    for (uint16_t i = 0; i < phNum; ++i) {
        if (phdr[i].p_type == PT_LOAD) {
            uint64_t v = static_cast<uint64_t>(phdr[i].p_vaddr);
            uint64_t m = static_cast<uint64_t>(phdr[i].p_memsz);
            if (!foundFirstLoad || v < firstLoadVaddr) {
                firstLoadVaddr = v;
                minLoadRaw = v;
                foundFirstLoad = true;
            }
            if (v + m > maxLoadRawEnd) {
                maxLoadRawEnd = v + m;
            }
        }
    }
    if (!foundFirstLoad) return false;

    uint64_t loadBias = firstLoadVaddr;
    uint64_t maxSpan = (maxLoadRawEnd > minLoadRaw) ? (maxLoadRawEnd - minLoadRaw) : static_cast<uint64_t>(flen);
    if (static_cast<uint64_t>(flen) > maxSpan) {
        maxSpan = static_cast<uint64_t>(flen);
    }

    uint64_t dynOff = 0, dynSize = 0;
    uint64_t armExidxOff = 0, armExidxSize = 0;
    uint64_t ehFrameHdrOff = 0, ehFrameHdrSize = 0;
    Elf_Phdr_Type execSeg{};
    bool hasExecSeg = false;
    Elf_Phdr_Type lastRwLoad{};
    bool hasLastRwLoad = false;
    Elf_Phdr_Type maxLoadSeg{};

    for (uint16_t i = 0; i < phNum; ++i) {
        uint64_t normV = NormalizeAddr(static_cast<uint64_t>(phdr[i].p_vaddr), loadBias, ptrbase, maxSpan);
        phdr[i].p_vaddr = static_cast<Elf_Addr_Type>(normV);
        phdr[i].p_paddr = static_cast<Elf_Addr_Type>(normV);
        phdr[i].p_offset = static_cast<decltype(phdr[i].p_offset)>(normV);

        uint64_t memsz = static_cast<uint64_t>(phdr[i].p_memsz);
        uint64_t clampedFilesz = (normV < flen) ? (std::min)(memsz, static_cast<uint64_t>(flen) - normV) : 0;
        phdr[i].p_filesz = static_cast<decltype(phdr[i].p_filesz)>(clampedFilesz);

        if (phdr[i].p_type == PT_LOAD) {
            if (static_cast<uint64_t>(phdr[i].p_vaddr) + static_cast<uint64_t>(phdr[i].p_memsz) >=
                static_cast<uint64_t>(maxLoadSeg.p_vaddr) + static_cast<uint64_t>(maxLoadSeg.p_memsz)) {
                maxLoadSeg = phdr[i];
            }
            if ((phdr[i].p_flags & PF_X) != 0 && !hasExecSeg) {
                execSeg = phdr[i];
                hasExecSeg = true;
            }
            if ((phdr[i].p_flags & PF_W) != 0) {
                if (!hasLastRwLoad ||
                    static_cast<uint64_t>(phdr[i].p_vaddr) + static_cast<uint64_t>(phdr[i].p_memsz) >
                    static_cast<uint64_t>(lastRwLoad.p_vaddr) + static_cast<uint64_t>(lastRwLoad.p_memsz)) {
                    lastRwLoad = phdr[i];
                    hasLastRwLoad = true;
                }
            }
        } else if (phdr[i].p_type == PT_DYNAMIC) {
            dynOff = normV;
            dynSize = clampedFilesz;
        } else if (phdr[i].p_type == PT_ARM_EXIDX || phdr[i].p_type == PT_LOPROC) {
            armExidxOff = normV;
            armExidxSize = clampedFilesz;
        } else if (phdr[i].p_type == PT_GNU_EH_FRAME) {
            ehFrameHdrOff = normV;
            ehFrameHdrSize = clampedFilesz;
        }
    }

    if (!hasLastRwLoad) {
        lastRwLoad = maxLoadSeg;
    }

    const uint64_t ptrAlign = sizeof(Elf_Addr_Type);

    uint64_t dynsymOff = 0, dynsymEnt = sizeof(Elf_Sym_Type);
    uint64_t dynstrOff = 0, dynstrSz = 0;
    uint64_t hashOff = 0, hashSz = 0;
    uint64_t gnuHashOff = 0, gnuHashSz = 0;
    uint64_t reldynOff = 0, reldynSz = 0, reldynEnt = 0;
    bool reldynIsRela = !isElf32;
    uint64_t relrOff = 0, relrSz = 0, relrEnt = ptrAlign;
    uint64_t androidRelOff = 0, androidRelSz = 0;
    bool androidRelIsRela = false;
    uint64_t jmprelOff = 0, pltrelSz = 0;
    bool pltrelIsRela = !isElf32;
    uint64_t initArrayOff = 0, initArraySz = 0;
    uint64_t finiArrayOff = 0, finiArraySz = 0;
    uint64_t preinitArrayOff = 0, preinitArraySz = 0;
    uint64_t pltGotOff = 0;
    uint64_t nDynSyms = 0;

    if (dynOff != 0 && dynSize >= sizeof(Elf_Dyn_Type) && InBounds(dynOff, dynSize, flen)) {
        Elf_Dyn_Type* dyn = reinterpret_cast<Elf_Dyn_Type*>(buffer + dynOff);
        size_t dynCount = static_cast<size_t>(dynSize / sizeof(Elf_Dyn_Type));

        for (size_t i = 0; i < dynCount; ++i) {
            uint64_t tag = static_cast<uint64_t>(dyn[i].d_tag);
            if (tag == DT_NULL) break;

            switch (tag) {
                case DT_SYMTAB:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    dynsymOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_SYMENT:
                    if (dyn[i].d_un.d_val >= sizeof(Elf_Sym_Type)) {
                        dynsymEnt = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    }
                    break;
                case DT_STRTAB:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    dynstrOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_STRSZ:
                    dynstrSz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_HASH:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    hashOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_GNU_HASH:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    gnuHashOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_REL:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    reldynOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    reldynIsRela = false;
                    break;
                case DT_RELA:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    reldynOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    reldynIsRela = true;
                    break;
                case DT_RELSZ:
                case DT_RELASZ:
                    reldynSz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_RELENT:
                case DT_RELAENT:
                    reldynEnt = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_RELR:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    relrOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_RELRSZ:
                    relrSz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_RELRENT:
                    if (dyn[i].d_un.d_val != 0) relrEnt = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_ANDROID_REL:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    androidRelOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    androidRelIsRela = false;
                    break;
                case DT_ANDROID_RELA:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    androidRelOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    androidRelIsRela = true;
                    break;
                case DT_ANDROID_RELSZ:
                case DT_ANDROID_RELASZ:
                    androidRelSz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_JMPREL:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    jmprelOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_PLTRELSZ:
                    pltrelSz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_PLTREL:
                    pltrelIsRela = (dyn[i].d_un.d_val == DT_RELA);
                    break;
                case DT_INIT_ARRAY:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    initArrayOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_INIT_ARRAYSZ:
                    initArraySz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_FINI_ARRAY:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    finiArrayOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_FINI_ARRAYSZ:
                    finiArraySz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_PREINIT_ARRAY:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    preinitArrayOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_PREINIT_ARRAYSZ:
                    preinitArraySz = static_cast<uint64_t>(dyn[i].d_un.d_val);
                    break;
                case DT_PLTGOT:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    pltGotOff = static_cast<uint64_t>(dyn[i].d_un.d_ptr);
                    break;
                case DT_INIT:
                case DT_FINI:
                case DT_VERSYM:
                case DT_VERDEF:
                case DT_VERNEED:
                    dyn[i].d_un.d_ptr = static_cast<Elf_Addr_Type>(NormalizeAddr(dyn[i].d_un.d_ptr, loadBias, ptrbase, maxSpan));
                    break;
                default:
                    break;
            }
        }
    }

    if (hashOff != 0 && InBounds(hashOff, 8, flen)) {
        uint32_t nbucket = 0, nchain = 0;
        std::memcpy(&nbucket, buffer + hashOff, 4);
        std::memcpy(&nchain, buffer + hashOff + 4, 4);
        uint64_t bytes = (static_cast<uint64_t>(nbucket) + static_cast<uint64_t>(nchain) + 2ULL) * 4ULL;
        if (InBounds(hashOff, bytes, flen)) {
            hashSz = bytes;
            nDynSyms = nchain;
        }
    }

    if (gnuHashOff != 0 && InBounds(gnuHashOff, 16, flen)) {
        uint32_t hdr[4]{};
        std::memcpy(hdr, buffer + gnuHashOff, 16);
        uint32_t nbuckets = hdr[0];
        uint32_t symoffset = hdr[1];
        uint32_t bloomSize = hdr[2];
        uint64_t bucketsOff = gnuHashOff + 16ULL + static_cast<uint64_t>(bloomSize) * ptrAlign;
        uint64_t chainsOff = bucketsOff + static_cast<uint64_t>(nbuckets) * 4ULL;
        if (nbuckets > 0 && InBounds(bucketsOff, static_cast<uint64_t>(nbuckets) * 4ULL, flen)) {
            uint32_t maxSym = 0;
            for (uint32_t b = 0; b < nbuckets; ++b) {
                uint32_t bucketSym = 0;
                std::memcpy(&bucketSym, buffer + bucketsOff + b * 4ULL, 4);
                if (bucketSym > maxSym) maxSym = bucketSym;
            }
            if (maxSym >= symoffset) {
                uint64_t idx = maxSym - symoffset;
                while (InBounds(chainsOff + idx * 4ULL, 4, flen)) {
                    uint32_t chainVal = 0;
                    std::memcpy(&chainVal, buffer + chainsOff + idx * 4ULL, 4);
                    ++idx;
                    if ((chainVal & 1U) != 0) break;
                }
                uint64_t gnuSymTotal = static_cast<uint64_t>(symoffset) + idx;
                gnuHashSz = (chainsOff + idx * 4ULL) - gnuHashOff;
                if (gnuSymTotal > nDynSyms) nDynSyms = gnuSymTotal;
            } else {
                gnuHashSz = chainsOff - gnuHashOff;
                if (nDynSyms == 0) nDynSyms = symoffset;
            }
        }
    }

    if (nDynSyms == 0 && dynsymOff != 0 && dynstrOff != 0 && dynstrSz != 0 &&
        InBounds(dynstrOff, dynstrSz, flen)) {
        uint64_t cur = dynsymOff;
        uint64_t symCount = 0;
        while (InBounds(cur, dynsymEnt, flen)) {
            const Elf_Sym_Type* sym = reinterpret_cast<const Elf_Sym_Type*>(buffer + cur);
            if (static_cast<uint64_t>(sym->st_name) >= dynstrSz) break;
            ++symCount;
            cur += dynsymEnt;
            if (dynstrOff > dynsymOff && cur >= dynstrOff) break;
        }
        nDynSyms = symCount;
    }

    uint32_t firstNonLocalSym = 1;
    uint64_t dynsymSz = 0;
    if (dynsymOff != 0 && nDynSyms > 0) {
        uint64_t maxPossible = (static_cast<uint64_t>(flen) - dynsymOff) / dynsymEnt;
        if (nDynSyms > maxPossible) nDynSyms = maxPossible;
        dynsymSz = nDynSyms * dynsymEnt;

        bool seenNonLocal = false;
        for (uint64_t i = 0; i < nDynSyms; ++i) {
            Elf_Sym_Type* sym = reinterpret_cast<Elf_Sym_Type*>(buffer + dynsymOff + i * dynsymEnt);
            if (sym->st_value != 0) {
                sym->st_value = static_cast<Elf_Addr_Type>(NormalizeAddr(static_cast<uint64_t>(sym->st_value), loadBias, ptrbase, maxSpan));
            }
            unsigned char info = sym->st_info;
            unsigned int bind = ELF_ST_BIND(info);
            unsigned int type = ELF_ST_TYPE(info);
            if (bind != STB_LOCAL && !seenNonLocal) {
                firstNonLocalSym = static_cast<uint32_t>(i);
                seenNonLocal = true;
            }
            if (type > STT_FILE) {
                unsigned int newType = STT_OBJECT;
                if (sym->st_value == 0) {
                    newType = STT_FUNC;
                } else {
                    uint32_t segFlags = GetSegmentFlags<Elf_Phdr_Type, Elf_Addr_Type>(phdr, phNum, static_cast<uint64_t>(sym->st_value));
                    if (segFlags & PF_X) newType = STT_FUNC;
                }
                sym->st_info = static_cast<unsigned char>((info & 0xF0U) | (newType & 0x0FU));
            }
        }
    }

    if (reldynOff != 0 && reldynSz != 0) {
        if (reldynIsRela) {
            if (reldynEnt == 0) reldynEnt = isElf32 ? sizeof(Elf32_Rela) : sizeof(Elf64_Rela);
            if constexpr (isElf32) {
                FixRelTable<Elf32_Rela, true>(buffer, flen, reldynOff, reldynSz, reldynEnt, machine, true, loadBias, ptrbase, maxSpan);
            } else {
                FixRelTable<Elf64_Rela, false>(buffer, flen, reldynOff, reldynSz, reldynEnt, machine, true, loadBias, ptrbase, maxSpan);
            }
        } else {
            if (reldynEnt == 0) reldynEnt = isElf32 ? sizeof(Elf32_Rel) : sizeof(Elf64_Rel);
            if constexpr (isElf32) {
                FixRelTable<Elf32_Rel, true>(buffer, flen, reldynOff, reldynSz, reldynEnt, machine, false, loadBias, ptrbase, maxSpan);
            } else {
                FixRelTable<Elf64_Rel, false>(buffer, flen, reldynOff, reldynSz, reldynEnt, machine, false, loadBias, ptrbase, maxSpan);
            }
        }
    }

    uint64_t pltEnt = 0;
    if (jmprelOff != 0 && pltrelSz != 0) {
        if (pltrelIsRela) {
            pltEnt = isElf32 ? sizeof(Elf32_Rela) : sizeof(Elf64_Rela);
            if constexpr (isElf32) {
                FixRelTable<Elf32_Rela, true>(buffer, flen, jmprelOff, pltrelSz, pltEnt, machine, true, loadBias, ptrbase, maxSpan);
            } else {
                FixRelTable<Elf64_Rela, false>(buffer, flen, jmprelOff, pltrelSz, pltEnt, machine, true, loadBias, ptrbase, maxSpan);
            }
        } else {
            pltEnt = isElf32 ? sizeof(Elf32_Rel) : sizeof(Elf64_Rel);
            if constexpr (isElf32) {
                FixRelTable<Elf32_Rel, true>(buffer, flen, jmprelOff, pltrelSz, pltEnt, machine, false, loadBias, ptrbase, maxSpan);
            } else {
                FixRelTable<Elf64_Rel, false>(buffer, flen, jmprelOff, pltrelSz, pltEnt, machine, false, loadBias, ptrbase, maxSpan);
            }
        }
    }

    if (relrOff != 0 && relrSz != 0) {
        DecodeAndUnrebaseRelr<Elf_Addr_Type>(buffer, flen, relrOff, relrSz, ptrbase, loadBias, maxSpan);
    }
    if (androidRelOff != 0 && androidRelSz != 0) {
        DecodeAndUnrebaseAndroidPacked<Elf_Addr_Type>(buffer, flen, androidRelOff, androidRelSz, machine, androidRelIsRela, ptrbase, loadBias, maxSpan);
    }

    auto unrebaseArray = [&](uint64_t arrOff, uint64_t arrSz) {
        if (arrOff == 0 || arrSz < ptrAlign || !InBounds(arrOff, arrSz, flen)) return;
        size_t cnt = static_cast<size_t>(arrSz / ptrAlign);
        for (size_t i = 0; i < cnt; ++i) {
            UnrebaseSlot<Elf_Addr_Type>(buffer, flen, arrOff + i * ptrAlign, ptrbase, loadBias, maxSpan, false, 0);
        }
    };
    unrebaseArray(preinitArrayOff, preinitArraySz);
    unrebaseArray(initArrayOff, initArraySz);
    unrebaseArray(finiArrayOff, finiArraySz);

    std::vector<SectionRecord<Elf_Shdr_Type>> sections;
    sections.push_back({"", Elf_Shdr_Type{}, SEC_NONE});

    auto addSec = [&](const char* name, int kind, Elf_Word_Type type, uint64_t flags, uint64_t addr, uint64_t size, uint64_t align, uint64_t entsize, Elf_Word_Type link = 0, Elf_Word_Type info = 0) -> int {
        if (size == 0) return -1;
        if (type != SHT_NOBITS && !InBounds(addr, size, flen)) return -1;
        SectionRecord<Elf_Shdr_Type> rec;
        rec.name = name;
        rec.kind = kind;
        rec.shdr.sh_type = type;
        rec.shdr.sh_flags = static_cast<decltype(rec.shdr.sh_flags)>(flags);
        rec.shdr.sh_addr = static_cast<Elf_Addr_Type>(addr);
        rec.shdr.sh_offset = static_cast<decltype(rec.shdr.sh_offset)>(addr);
        rec.shdr.sh_size = static_cast<decltype(rec.shdr.sh_size)>(size);
        rec.shdr.sh_link = link;
        rec.shdr.sh_info = info;
        rec.shdr.sh_addralign = static_cast<decltype(rec.shdr.sh_addralign)>(align);
        rec.shdr.sh_entsize = static_cast<decltype(rec.shdr.sh_entsize)>(entsize);
        int idx = static_cast<int>(sections.size());
        sections.push_back(std::move(rec));
        return idx;
    };

    int dynsymIdx = addSec(".dynsym", SEC_DYNSYM, SHT_DYNSYM, SHF_ALLOC, dynsymOff, dynsymSz, ptrAlign, dynsymEnt, 0, firstNonLocalSym);
    int dynstrIdx = addSec(".dynstr", SEC_DYNSTR, SHT_STRTAB, SHF_ALLOC, dynstrOff, dynstrSz, 1, 0);
    if (hashOff != 0 && hashSz != 0) {
        addSec(".hash", SEC_HASH, SHT_HASH, SHF_ALLOC, hashOff, hashSz, ptrAlign, 4);
    }
    if (gnuHashOff != 0 && gnuHashSz != 0) {
        addSec(".gnu.hash", SEC_GNU_HASH, SHT_GNU_HASH, SHF_ALLOC, gnuHashOff, gnuHashSz, ptrAlign, 0);
    }
    if (reldynOff != 0 && reldynSz != 0) {
        addSec(reldynIsRela ? ".rela.dyn" : ".rel.dyn", SEC_RELDYN, reldynIsRela ? SHT_RELA : SHT_REL, SHF_ALLOC, reldynOff, reldynSz, ptrAlign, reldynEnt);
    }
    if (relrOff != 0 && relrSz != 0) {
        addSec(".relr.dyn", SEC_RELR, SHT_RELR, SHF_ALLOC, relrOff, relrSz, ptrAlign, relrEnt);
    }

    uint64_t relpltCount = (pltEnt != 0) ? (pltrelSz / pltEnt) : 0;
    int relpltIdx = -1;
    if (jmprelOff != 0 && pltrelSz != 0) {
        relpltIdx = addSec(pltrelIsRela ? ".rela.plt" : ".rel.plt", SEC_RELPLT, pltrelIsRela ? SHT_RELA : SHT_REL, SHF_ALLOC, jmprelOff, pltrelSz, ptrAlign, pltEnt);
    }

    uint64_t pltOff = 0, pltSz = 0;
    int pltIdx = -1;
    bool pltAtTail = false;
    if (jmprelOff != 0 && pltrelSz != 0 && hasExecSeg) {
        uint64_t pltAlign = 16ULL;
        uint64_t pltHeader = (machine == EM_AARCH64) ? 32ULL : (machine == EM_ARM ? 20ULL : 16ULL);
        uint64_t pltEntrySz = (machine == EM_AARCH64 || machine == EM_X86_64 || machine == EM_386) ? 16ULL : 12ULL;
        uint64_t execStart = static_cast<uint64_t>(execSeg.p_vaddr);
        uint64_t execEnd = execStart + static_cast<uint64_t>(execSeg.p_filesz);
        uint64_t estPltSz = AlignUp(pltHeader + relpltCount * pltEntrySz, pltAlign);
        uint64_t candHead = AlignUp((std::max)(jmprelOff + pltrelSz, execStart), (machine == EM_ARM ? 4ULL : 16ULL));
        uint64_t candTail = (execEnd > execStart + estPltSz) ? AlignDown(execEnd - estPltSz, pltAlign) : 0;

        bool tailMatched = false;
        if (candTail >= execStart) {
            uint64_t scanStart = (candTail > 64ULL && candTail - 64ULL >= execStart) ? candTail - 64ULL : execStart;
            for (uint64_t probe = AlignUp(scanStart, 4ULL); probe + estPltSz <= execEnd; probe += 4ULL) {
                if (MatchPltSignature(buffer, flen, probe, machine)) {
                    pltOff = probe;
                    pltSz = execEnd - probe;
                    pltAtTail = true;
                    tailMatched = true;
                    break;
                }
            }
        }

        if (!tailMatched) {
            bool headLooksPlt = MatchPltSignature(buffer, flen, candHead, machine);
            bool hasPostRelMeta = (armExidxOff > jmprelOff && armExidxOff < execEnd) ||
                                  (ehFrameHdrOff > jmprelOff && ehFrameHdrOff < execEnd);
            if (!headLooksPlt && hasPostRelMeta && candTail >= execStart && candTail + estPltSz <= execEnd) {
                pltOff = candTail;
                pltSz = execEnd - candTail;
                pltAtTail = true;
            } else if (candHead < execEnd && candHead + estPltSz <= execEnd) {
                pltOff = candHead;
                pltSz = estPltSz;
                pltAtTail = false;
            }
        }

        if (pltOff != 0 && pltSz != 0) {
            pltIdx = addSec(".plt", SEC_PLT, SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, pltOff, pltSz, pltAlign, (machine == EM_386 || machine == EM_X86_64) ? pltEntrySz : 0);
        }
    }

    if (hasExecSeg) {
        uint64_t execStart = static_cast<uint64_t>(execSeg.p_vaddr);
        uint64_t execEnd = execStart + static_cast<uint64_t>(execSeg.p_filesz);
        uint64_t codeUpper = (pltAtTail && pltOff > execStart) ? pltOff : execEnd;

        uint64_t minPc = FindMinTextPcFromEhFrameHdr(buffer, flen, ehFrameHdrOff, ehFrameHdrSize, execStart, codeUpper);
        if (minPc == UINT64_MAX && armExidxOff != 0) {
            minPc = FindMinTextPcFromArmExidx(buffer, flen, armExidxOff, armExidxSize, execStart, codeUpper);
        }

        uint64_t textStart = execStart;
        uint64_t textEnd = codeUpper;

        if (minPc != UINT64_MAX && minPc >= execStart && minPc < codeUpper) {
            textStart = AlignDown(minPc, (machine == EM_ARM) ? 4ULL : 16ULL);
            if (!pltAtTail && pltOff >= execStart && pltOff + pltSz <= textStart) {
                textStart = (std::max)(textStart, AlignUp(pltOff + pltSz, 4ULL));
            }
            if (armExidxOff > textStart && armExidxOff < textEnd) {
                textEnd = armExidxOff;
            }
        } else {
            uint64_t metaEnd = execStart;
            for (const auto& s : sections) {
                if (s.kind == SEC_PLT && pltAtTail) continue;
                uint64_t sStart = static_cast<uint64_t>(s.shdr.sh_addr);
                uint64_t sEnd = sStart + static_cast<uint64_t>(s.shdr.sh_size);
                if (sStart >= execStart && sEnd <= codeUpper && sEnd > metaEnd) {
                    metaEnd = sEnd;
                }
            }
            if (ehFrameHdrOff >= execStart && ehFrameHdrOff + ehFrameHdrSize <= codeUpper &&
                ehFrameHdrOff + ehFrameHdrSize > metaEnd) {
                metaEnd = ehFrameHdrOff + ehFrameHdrSize;
            }
            if (armExidxOff >= execStart && armExidxOff + armExidxSize <= codeUpper) {
                if (pltAtTail) {
                    if (armExidxOff + armExidxSize > metaEnd) metaEnd = armExidxOff + armExidxSize;
                } else if (armExidxOff > metaEnd) {
                    textEnd = armExidxOff;
                }
            }
            if (metaEnd > execStart) textStart = AlignUp(metaEnd, 16);
        }

        if (textEnd > textStart) {
            addSec(".text", SEC_TEXT, SHT_PROGBITS, SHF_ALLOC | SHF_EXECINSTR, textStart, textEnd - textStart, 16, 0);
        }
    }

    if (armExidxOff != 0 && armExidxSize != 0) {
        addSec(".ARM.exidx", SEC_ARMEXIDX, SHT_LOPROC, SHF_ALLOC, armExidxOff, armExidxSize, 4, 8);
    }
    if (ehFrameHdrOff != 0 && ehFrameHdrSize != 0) {
        addSec(".eh_frame_hdr", SEC_EH_FRAME_HDR, SHT_PROGBITS, SHF_ALLOC, ehFrameHdrOff, ehFrameHdrSize, 4, 0);
    }

    if (preinitArrayOff != 0 && preinitArraySz != 0) {
        addSec(".preinit_array", SEC_PREINIT_ARRAY, SHT_PREINIT_ARRAY, SHF_WRITE | SHF_ALLOC, preinitArrayOff, preinitArraySz, ptrAlign, ptrAlign);
    }
    if (initArrayOff != 0 && initArraySz != 0) {
        addSec(".init_array", SEC_INIT_ARRAY, SHT_INIT_ARRAY, SHF_WRITE | SHF_ALLOC, initArrayOff, initArraySz, ptrAlign, ptrAlign);
    }
    if (finiArrayOff != 0 && finiArraySz != 0) {
        addSec(".fini_array", SEC_FINI_ARRAY, SHT_FINI_ARRAY, SHF_WRITE | SHF_ALLOC, finiArrayOff, finiArraySz, ptrAlign, ptrAlign);
    }
    if (dynOff != 0 && dynSize != 0) {
        addSec(".dynamic", SEC_DYNAMIC, SHT_DYNAMIC, SHF_WRITE | SHF_ALLOC, dynOff, dynSize, ptrAlign, sizeof(Elf_Dyn_Type));
    }

    Elf_Phdr_Type gotSeg = lastRwLoad;
    if (pltGotOff != 0) {
        for (uint16_t i = 0; i < phNum; ++i) {
            if (phdr[i].p_type != PT_LOAD) continue;
            uint64_t sStart = static_cast<uint64_t>(phdr[i].p_vaddr);
            uint64_t sEnd = sStart + static_cast<uint64_t>(phdr[i].p_filesz);
            if (pltGotOff >= sStart && pltGotOff < sEnd) {
                gotSeg = phdr[i];
                break;
            }
        }
    }

    uint64_t gotSegStart = static_cast<uint64_t>(gotSeg.p_vaddr);
    uint64_t gotSegEnd = gotSegStart + static_cast<uint64_t>(gotSeg.p_filesz);
    uint64_t rwStart = static_cast<uint64_t>(lastRwLoad.p_vaddr);
    uint64_t rwEnd = rwStart + static_cast<uint64_t>(lastRwLoad.p_filesz);
    uint64_t gotEndInRw = 0;

    if (pltGotOff != 0 && pltGotOff >= gotSegStart && pltGotOff < gotSegEnd) {
        uint64_t gotBase = pltGotOff;
        if (dynOff >= gotSegStart && dynOff + dynSize <= pltGotOff && pltGotOff - (dynOff + dynSize) < 0x4000) {
            gotBase = dynOff + dynSize;
        }
        uint64_t estGotEnd = pltGotOff + (relpltCount + 3ULL) * ptrAlign;
        if (estGotEnd > gotSegEnd) estGotEnd = gotSegEnd;
        if (gotSegStart == rwStart) {
            uint64_t alignedGotEnd = AlignDown(estGotEnd, 0x1000ULL);
            if (alignedGotEnd > pltGotOff) estGotEnd = alignedGotEnd;
        } else {
            estGotEnd = gotSegEnd;
        }
        if (estGotEnd > gotBase) {
            addSec(".got", SEC_GOT, SHT_PROGBITS, SHF_WRITE | SHF_ALLOC, gotBase, estGotEnd - gotBase, ptrAlign, ptrAlign);
            if (gotSegStart == rwStart) gotEndInRw = estGotEnd;
        }
    }

    uint64_t dataStart = rwStart;
    if (gotEndInRw > dataStart && gotEndInRw < rwEnd) {
        dataStart = AlignUp(gotEndInRw, ptrAlign);
    } else if (dynOff >= rwStart && dynOff + dynSize > dataStart && dynOff + dynSize < rwEnd) {
        dataStart = AlignUp(dynOff + dynSize, ptrAlign);
    }
    if (dataStart < rwEnd) {
        addSec(".data", SEC_DATA, SHT_PROGBITS, SHF_WRITE | SHF_ALLOC, dataStart, rwEnd - dataStart, ptrAlign, 0);
    }

    for (auto& s : sections) {
        switch (s.kind) {
            case SEC_DYNSYM:
                if (dynstrIdx >= 0) s.shdr.sh_link = static_cast<Elf_Word_Type>(dynstrIdx);
                break;
            case SEC_DYNAMIC:
                if (dynstrIdx >= 0) s.shdr.sh_link = static_cast<Elf_Word_Type>(dynstrIdx);
                break;
            case SEC_HASH:
            case SEC_GNU_HASH:
            case SEC_RELDYN:
                if (dynsymIdx >= 0) s.shdr.sh_link = static_cast<Elf_Word_Type>(dynsymIdx);
                break;
            case SEC_RELPLT:
                if (dynsymIdx >= 0) s.shdr.sh_link = static_cast<Elf_Word_Type>(dynsymIdx);
                if (pltIdx >= 0) s.shdr.sh_info = static_cast<Elf_Word_Type>(pltIdx);
                break;
            case SEC_TEXT:
                for (size_t k = 0; k < sections.size(); ++k) {
                    if (sections[k].kind == SEC_TEXT) {
                        for (auto& ex : sections) {
                            if (ex.kind == SEC_ARMEXIDX) ex.shdr.sh_link = static_cast<Elf_Word_Type>(k);
                        }
                        break;
                    }
                }
                break;
            default:
                break;
        }
    }
    (void)relpltIdx;

    SectionRecord<Elf_Shdr_Type> shstrRec;
    shstrRec.name = ".shstrtab";
    shstrRec.kind = SEC_SHSTRTAB;
    shstrRec.shdr.sh_type = SHT_STRTAB;
    shstrRec.shdr.sh_flags = 0;
    shstrRec.shdr.sh_addr = 0;
    shstrRec.shdr.sh_offset = static_cast<decltype(shstrRec.shdr.sh_offset)>(flen);
    shstrRec.shdr.sh_addralign = 1;
    sections.push_back(std::move(shstrRec));

    std::string shstrtab;
    shstrtab.push_back('\0');
    for (auto& s : sections) {
        if (s.name.empty()) {
            s.shdr.sh_name = 0;
        } else {
            s.shdr.sh_name = static_cast<Elf_Word_Type>(shstrtab.size());
            shstrtab.append(s.name);
            shstrtab.push_back('\0');
        }
    }
    sections.back().shdr.sh_size = static_cast<decltype(sections.back().shdr.sh_size)>(shstrtab.size());

    ehdr.e_entry = static_cast<Elf_Addr_Type>(NormalizeAddr(static_cast<uint64_t>(ehdr.e_entry), loadBias, ptrbase, maxSpan));
    ehdr.e_shnum = static_cast<uint16_t>(sections.size());
    ehdr.e_shstrndx = static_cast<uint16_t>(sections.size() - 1);
    ehdr.e_shentsize = sizeof(Elf_Shdr_Type);
    ehdr.e_shoff = static_cast<decltype(ehdr.e_shoff)>(flen + shstrtab.size());

    std::vector<Elf_Shdr_Type> finalShdrs;
    finalShdrs.reserve(sections.size());
    for (const auto& s : sections) {
        finalShdrs.push_back(s.shdr);
    }

    if (std::fwrite(&ehdr, sizeof(Elf_Ehdr_Type), 1, fw) != 1) return false;
    if (flen > sizeof(Elf_Ehdr_Type)) {
        if (std::fwrite(buffer + sizeof(Elf_Ehdr_Type), 1, flen - sizeof(Elf_Ehdr_Type), fw) != (flen - sizeof(Elf_Ehdr_Type))) {
            return false;
        }
    }
    if (std::fwrite(shstrtab.data(), 1, shstrtab.size(), fw) != shstrtab.size()) return false;
    if (std::fwrite(finalShdrs.data(), sizeof(Elf_Shdr_Type), finalShdrs.size(), fw) != finalShdrs.size()) return false;
    return true;
}

int fix_so(const char* openPath, const char* outPutPath, uint64_t ptrbase) {
    if (!openPath || !outPutPath) return -1;

    FILE* fr = std::fopen(openPath, "rb");
    if (!fr) return -3;

    if (std::fseek(fr, 0, SEEK_END) != 0) {
        std::fclose(fr);
        return -2;
    }
    long rawLen = std::ftell(fr);
    std::rewind(fr);
    if (rawLen < EI_NIDENT) {
        std::fclose(fr);
        return -5;
    }

    size_t flen = static_cast<size_t>(rawLen);
    std::vector<uint8_t> buffer(flen);
    if (std::fread(buffer.data(), 1, flen, fr) != flen) {
        std::fclose(fr);
        return -2;
    }
    std::fclose(fr);

    if (buffer[0] != ELFMAG0 || buffer[1] != ELFMAG1 || buffer[2] != ELFMAG2 || buffer[3] != ELFMAG3) {
        return -5;
    }

    const uint8_t elfClass = buffer[EI_CLASS];
    if (elfClass != ELFCLASS32 && elfClass != ELFCLASS64) {
        return -5;
    }

    FILE* fw = std::fopen(outPutPath, "wb");
    if (!fw) return -4;

    bool ok = false;
    if (elfClass == ELFCLASS32) {
        ok = RebuildElf<Elf32_Ehdr, Elf32_Shdr, Elf32_Phdr, Elf32_Word, Elf32_Addr, Elf32_Sym, Elf32_Dyn, true>(buffer, fw, ptrbase);
    } else {
        ok = RebuildElf<Elf64_Ehdr, Elf64_Shdr, Elf64_Phdr, Elf64_Word, Elf64_Addr, Elf64_Sym, Elf64_Dyn, false>(buffer, fw, ptrbase);
    }

    std::fclose(fw);
    return ok ? 0 : -6;
}
