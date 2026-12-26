#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <bit>

#if defined(__x86_64__) || defined(_M_X64)
#include <wmmintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#elif defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif

namespace forzero {
namespace crc32_detail {

// IEEE CRC-32 used by the binary content formats. Process sixteen independent
// table lookups at a time. The first word may be unaligned, even in a header.
inline std::uint32_t portable(std::uint32_t crc,const void* data,std::size_t len) {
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

#if defined(__x86_64__) || defined(_M_X64)
inline bool has_clmul() {
#if defined(_MSC_VER)
    int info[4];
    __cpuid(info,1);
    return (info[2]&2)!=0;
#else
    return __builtin_cpu_supports("pclmul");
#endif
}

// Multipliers for the reflected IEEE polynomial, one for each 64-bit half.
// Use the same bit recurrence as the portable path to derive them at compile time.
constexpr std::uint64_t factor(int bits) {
    std::uint32_t c=0x80000000u;
    for(int i=0;i<bits;++i) c=(c>>1)^((c&1u)?0xedb88320u:0u);
    return std::uint64_t(c)<<1;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((target("pclmul")))
#endif
inline std::uint32_t fold(std::uint32_t crc,const std::uint8_t* p,std::size_t len) {
    // Four lanes hide multiply latency. All loads stay inside the source
    // span, which may be an unaligned view of a memory-mapped file.
    const auto stride=_mm_set_epi64x(factor(512-32),factor(512+32));
    const auto single=_mm_set_epi64x(factor(128-32),factor(128+32));
    __m128i lanes[4];
    std::memcpy(lanes,p,64);
    lanes[0]=_mm_xor_si128(lanes[0],_mm_cvtsi32_si128(static_cast<int>(crc)));
    p+=64;
    len-=64;
    for(;len>=64;len-=64,p+=64) {
        for(int i=0;i<4;++i) {
            const auto a=_mm_clmulepi64_si128(lanes[i],stride,0x00);
            const auto b=_mm_clmulepi64_si128(lanes[i],stride,0x11);
            __m128i next;
            std::memcpy(&next,p+16*i,16);
            lanes[i]=_mm_xor_si128(next,_mm_xor_si128(a,b));
        }
    }
    auto merged=lanes[0];
    for(int i=1;i<4;++i) {
        const auto lo=_mm_clmulepi64_si128(merged,single,0x00);
        const auto hi=_mm_clmulepi64_si128(merged,single,0x11);
        merged=_mm_xor_si128(lanes[i],_mm_xor_si128(lo,hi));
    }
    return portable(portable(0,&merged,16),p,len);
}
#endif

} // namespace crc32_detail

inline std::uint32_t crc32_update(std::uint32_t crc,const void* data,std::size_t len) {
    auto* p=static_cast<const std::uint8_t*>(data);
#if defined(__x86_64__) || defined(_M_X64)
    if(len>=256) {
        static const bool supported=crc32_detail::has_clmul();
        if(supported) return crc32_detail::fold(crc,p,len);
    }
#elif defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
    if constexpr(std::endian::native==std::endian::little) {
        for(;len>=8;len-=8,p+=8) {
            std::uint64_t word;
            std::memcpy(&word,p,sizeof(word));
            crc=__crc32d(crc,word);
        }
    }
#endif
    return crc32_detail::portable(crc,p,len);
}

inline std::uint32_t crc32_bytes(const void* data, std::size_t len) {
    return crc32_update(0xFFFFFFFFu, data, len) ^ 0xFFFFFFFFu;
}

} // namespace forzero
