#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace forzero {

// IEEE CRC-32 used by the existing binary content formats. Slicing by eight
// keeps loading large maps off the byte-by-byte dependency chain. Byte loads
// work on unaligned headers, and the tail also covers small incremental reads.
inline std::uint32_t crc32_update(std::uint32_t crc,const void* data,std::size_t len) {
    static constexpr auto table=[] {
        std::array<std::array<std::uint32_t,256>,8> result{};
        for(std::size_t i=0;i<256;++i) {
            auto c=std::uint32_t(i);
            for(auto& slice:result) {
                for(int bit=0;bit<8;++bit) c=(c>>1)^((c&1u)?0xedb88320u:0u);
                slice[i]=c;
            }
        }
        return result;
    }();
    auto* p=static_cast<const std::uint8_t*>(data);
    for(;len>=8;len-=8,p+=8) {
        crc=table[7][p[0]^std::uint8_t(crc)] ^ table[6][p[1]^std::uint8_t(crc>>8)] ^
            table[5][p[2]^std::uint8_t(crc>>16)] ^ table[4][p[3]^std::uint8_t(crc>>24)] ^
            table[3][p[4]] ^ table[2][p[5]] ^ table[1][p[6]] ^ table[0][p[7]];
    }
    for(std::size_t i=0;i<len;++i) crc=table[0][std::uint8_t(crc)^p[i]]^(crc>>8);
    return crc;
}

inline std::uint32_t crc32_bytes(const void* data, std::size_t len) {
    return crc32_update(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

} // namespace forzero
