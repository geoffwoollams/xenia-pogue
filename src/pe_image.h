// The headers of a Windows program (PE32), as far as xenia-edge reads them in a game's. scripts/prepare.sh puts this in the
// place of xenia-edge's src/xenia/base/pe_image.h, which is Microsoft's. Written from the format's documentation:
// https://learn.microsoft.com/windows/win32/debug/pe-format. The names are the ones xenia-edge uses.
#pragma once

#include <cstddef>
#include <cstdint>

constexpr uint16_t XIMAGE_DOS_SIGNATURE = 0x5A4D;     // "MZ"
constexpr uint32_t XIMAGE_NT_SIGNATURE = 0x00004550;  // "PE", 0, 0
constexpr uint16_t XIMAGE_FILE_MACHINE_POWERPCBE = 0x01F2;
constexpr uint16_t XIMAGE_FILE_32BIT_MACHINE = 0x0100;
constexpr uint16_t XIMAGE_NT_OPTIONAL_HDR32_MAGIC = 0x010B;  // PE32
constexpr uint16_t XIMAGE_SUBSYSTEM_XBOX = 14;

struct XIMAGE_DOS_HEADER {
  uint16_t e_magic;
  uint8_t skipped[58];
  int32_t e_lfanew;  // where the PE headers are
};
static_assert(offsetof(XIMAGE_DOS_HEADER, e_lfanew) == 0x3C && sizeof(XIMAGE_DOS_HEADER) == 64);

struct XIMAGE_FILE_HEADER {
  uint16_t Machine;
  uint16_t NumberOfSections;
  uint8_t skipped[12];  // the time, and symbols
  uint16_t SizeOfOptionalHeader;
  uint16_t Characteristics;
};
static_assert(sizeof(XIMAGE_FILE_HEADER) == 20);

struct XIMAGE_DATA_DIRECTORY {
  uint32_t VirtualAddress;
  uint32_t Size;
};

struct XIMAGE_OPTIONAL_HEADER32 {
  uint16_t Magic;
  uint8_t skipped1[26];
  uint32_t ImageBase;
  uint8_t skipped2[24];
  uint32_t SizeOfImage;
  uint32_t SizeOfHeaders;
  uint32_t skipped3;
  uint16_t Subsystem;
  uint8_t skipped4[22];
  uint32_t NumberOfRvaAndSizes;
  XIMAGE_DATA_DIRECTORY DataDirectory[16];
};
static_assert(offsetof(XIMAGE_OPTIONAL_HEADER32, ImageBase) == 28 && offsetof(XIMAGE_OPTIONAL_HEADER32, SizeOfImage) == 56 &&
              offsetof(XIMAGE_OPTIONAL_HEADER32, SizeOfHeaders) == 60 && offsetof(XIMAGE_OPTIONAL_HEADER32, Subsystem) == 68 &&
              offsetof(XIMAGE_OPTIONAL_HEADER32, NumberOfRvaAndSizes) == 92 && sizeof(XIMAGE_OPTIONAL_HEADER32) == 224);
constexpr uint16_t XIMAGE_SIZEOF_NT_OPTIONAL_HEADER = sizeof(XIMAGE_OPTIONAL_HEADER32);

struct XIMAGE_NT_HEADERS32 {
  uint32_t Signature;
  XIMAGE_FILE_HEADER FileHeader;
  XIMAGE_OPTIONAL_HEADER32 OptionalHeader;
};
static_assert(sizeof(XIMAGE_NT_HEADERS32) == 248);

struct XIMAGE_SECTION_HEADER {
  uint8_t Name[8];
  struct {
    uint32_t VirtualSize;
  } Misc;
  uint32_t VirtualAddress;
  uint32_t SizeOfRawData;
  uint32_t PointerToRawData;
  uint8_t skipped[12];  // relocations and line numbers
  uint32_t Characteristics;
};
static_assert(offsetof(XIMAGE_SECTION_HEADER, Characteristics) == 36 && sizeof(XIMAGE_SECTION_HEADER) == 40);

// The sections follow the optional header, which says its own size
inline const XIMAGE_SECTION_HEADER* XIMAGE_FIRST_SECTION(const XIMAGE_NT_HEADERS32* headers) {
  return reinterpret_cast<const XIMAGE_SECTION_HEADER*>(reinterpret_cast<const uint8_t*>(&headers->OptionalHeader) +
                                                        headers->FileHeader.SizeOfOptionalHeader);
}
