#pragma once

#include <cstdint>

namespace bundle {

inline constexpr char     MAGIC[4]   = {'C', 'V', 'B', 'F'};
inline constexpr uint32_t VERSION    = 1;

enum class EntryType : uint8_t { Video = 0, Qr = 1 };

#pragma pack(push, 1)

struct Header {
    char     magic[4];
    uint32_t version;
    uint32_t entry_count;
    uint32_t _reserved;
};
static_assert(sizeof(Header) == 16);

struct Entry {
    uint8_t  type;
    uint8_t  _reserved[7];
    uint64_t offset;
    uint64_t size;
    char     name[64];
};
static_assert(sizeof(Entry) == 88);

#pragma pack(pop)

} // namespace bundle
