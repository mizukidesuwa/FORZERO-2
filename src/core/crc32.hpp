#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <bit>

namespace forzero {

// IEEE CRC-32 used by the binary content formats. Process sixteen independent
// table lookups at a time. The first word may be unaligned, even in a header.
inline std::uint32_t crc32_update(std::uint32_t crc,const void* data,std::size_t len) {
    static constexpr auto table=[] {
        std::array<std::array<std::uint32_t,256>,16> result{};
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
    for(;len>=16;len-=16,p+=16) {
        std::uint32_t word;
        if constexpr(std::endian::native==std::endian::little) std::memcpy(&word,p,4);
        else word=p[0]|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16)|(std::uint32_t(p[3])<<24);
        word^=crc;
        crc=table[15][std::uint8_t(word)] ^ table[14][std::uint8_t(word>>8)] ^
            table[13][std::uint8_t(word>>16)] ^ table[12][word>>24];
        for(int j=4;j<16;++j) crc^=table[15-j][p[j]];
    }
    for(std::size_t i=0;i<len;++i) crc=table[0][std::uint8_t(crc)^p[i]]^(crc>>8);
    return crc;
}

inline std::uint32_t crc32_bytes(const void* data, std::size_t len) {
    return crc32_update(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

} // namespace forzero
