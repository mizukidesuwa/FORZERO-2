#include "render/map_extras.hpp"

#include "core/crc32.hpp"
#include "core/read_only_file.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <stdexcept>

namespace forzero {

namespace {

std::string read_fixed_str(const char* src, std::size_t max_len) {
    std::size_t n = 0;
    while (n < max_len && src[n] != '\0') ++n;
    return std::string(src, n);
}

template<class T>
void read_slice(std::span<const std::uint8_t> bytes,std::uint64_t offset,std::size_t count,std::vector<T>& dst) {
    if(!count) return;
    if(offset>bytes.size() || count>(bytes.size()-offset)/sizeof(T))
        throw std::runtime_error("Roadside data outside package");
    dst.resize(count);
    std::memcpy(dst.data(),bytes.data()+offset,count*sizeof(T));
}

void validate_indices(const std::vector<std::uint32_t>& indices,std::uint32_t vertex_count) {
    if(indices.size()%3 || std::any_of(indices.begin(),indices.end(),[&](auto i){return i>=vertex_count;}))
        throw std::runtime_error("Roadside index outside vertex array");
}

template<unsigned Bpp>
void unpack_rows(std::span<const std::uint8_t> encoded,std::uint32_t width,std::size_t rows,
                 std::vector<std::uint32_t>* offsets,std::uint8_t* out) {
    const auto* p=encoded.data();
    const auto* end=p+encoded.size();
    for(std::size_t i=0;i<rows;++i) {
        if(offsets) offsets->push_back(std::uint32_t(p-encoded.data()));
        for(std::uint32_t left=width;left;) {
            if(end-p<2) throw std::runtime_error("Invalid sign row");
            const auto n=unsigned(p[0])|((p[1]&127u)<<8);
            const bool run=p[1]&128u;
            p+=2;
            const auto bytes=(run?1u:n)*Bpp;
            if(!n || n>left || bytes>std::size_t(end-p)) throw std::runtime_error("Invalid sign run");
            if(out) {
                if(!run) std::memcpy(out,p,bytes);
                else if constexpr(Bpp==1) std::memset(out,*p,n);
                else for(unsigned k=0;k<n;++k) std::memcpy(out+k*Bpp,p,Bpp);
                out+=n*Bpp;
            }
            left-=n;
            p+=bytes;
        }
    }
    if(p!=end) throw std::runtime_error("Trailing sign bytes");
    if(offsets) offsets->push_back(std::uint32_t(encoded.size()));
}

} // namespace

void SignGroupData::index_runs() {
    const auto rows=std::size_t(height)*layer_count;
    if(rows>pixels.size()/(is_mask?3:6) || pixels.size()>UINT32_MAX)
        throw std::runtime_error("Invalid sign row count");
    row_offsets.clear();
    row_offsets.reserve(rows+1);
    if(is_mask) unpack_rows<1>(pixels,width,rows,&row_offsets,nullptr);
    else unpack_rows<4>(pixels,width,rows,&row_offsets,nullptr);
}

void SignGroupData::copy_rows(std::uint8_t* out,std::uint32_t first,std::uint32_t count) const {
    if(first>std::size_t(height)*layer_count || count>std::size_t(height)*layer_count-first)
        throw std::runtime_error("Sign rows out of range");
    if(row_offsets.empty()) {
        const auto stride=std::size_t(width)*(is_mask?1:4);
        std::memcpy(out,pixels.data()+stride*first,count*stride);
        return;
    }
    const auto start=row_offsets[first];
    const auto part=pixels.subspan(start,row_offsets[first+count]-start);
    if(is_mask) unpack_rows<1>(part,width,count,nullptr,out);
    else unpack_rows<4>(part,width,count,nullptr,out);
}

PropPack load_prop_pack(const std::string& path) {
    PropPack pack;
    if(!std::filesystem::exists(path)) return pack;
    ReadOnlyFile source;
    if(!source.open(path)) throw std::runtime_error("Cannot open FZPR: "+path);
    const auto bytes=source.bytes();
    if (bytes.size() < 16u) throw std::runtime_error("FZPR header truncated: " + path);
    if (std::memcmp(bytes.data(), "FZPR", 4) != 0) throw std::runtime_error("Invalid FZPR magic: " + path);

    auto read_u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        std::memcpy(&v, bytes.data() + off, 4);
        return v;
    };
    auto read_u64 = [&](std::size_t off) -> std::uint64_t {
        std::uint64_t v = 0;
        std::memcpy(&v, bytes.data() + off, 8);
        return v;
    };
    auto read_f32 = [&](std::size_t off) -> float {
        float v = 0.0f;
        std::memcpy(&v, bytes.data() + off, 4);
        return v;
    };

    const std::uint32_t version = read_u32(4);
    if (version != 1u) throw std::runtime_error("Unsupported FZPR version: " + std::to_string(version));
    const std::uint32_t expected_crc = read_u32(8);
    const std::uint32_t actual_crc = crc32_bytes(bytes.data() + 12u, bytes.size() - 12u);
    if (actual_crc != expected_crc) throw std::runtime_error("FZPR CRC32 mismatch: " + path);
    pack.crc32=expected_crc;

    const std::uint32_t proto_count = read_u32(12);
    constexpr std::size_t kEntrySize = 112u; // 32 + 4 + 12 + 20 + 40 + 4 pad = 112
    if (16u + static_cast<std::size_t>(proto_count) * kEntrySize > bytes.size()) {
        throw std::runtime_error("FZPR table truncated: " + path);
    }

    pack.prototypes.reserve(proto_count);
    for (std::uint32_t i = 0; i < proto_count; ++i) {
        const std::size_t base = 16u + static_cast<std::size_t>(i) * kEntrySize;
        PropPrototypeData p;
        p.name = read_fixed_str(reinterpret_cast<const char*>(bytes.data()+base), 32);
        p.flags = read_u32(base + 32);
        p.radius = read_f32(base + 36);
        p.bottom = read_f32(base + 40);
        p.top = read_f32(base + 44);
        const std::uint32_t v_count = read_u32(base + 48);
        const std::uint32_t i_count = read_u32(base + 52);
        const std::uint32_t fv_count = read_u32(base + 56);
        const std::uint32_t fi_count = read_u32(base + 60);
        const std::uint32_t inst_count = read_u32(base + 64);
        // base + 68 is u32 reserved pad
        const std::uint64_t v_off = read_u64(base + 72);
        const std::uint64_t i_off = read_u64(base + 80);
        const std::uint64_t fv_off = read_u64(base + 88);
        const std::uint64_t fi_off = read_u64(base + 96);
        const std::uint64_t inst_off = read_u64(base + 104);

        read_slice(bytes,v_off,std::size_t(v_count)*11,p.vertices);
        read_slice(bytes,i_off,i_count,p.indices);
        read_slice(bytes,fv_off,std::size_t(fv_count)*11,p.far_vertices);
        read_slice(bytes,fi_off,fi_count,p.far_indices);
        read_slice(bytes,inst_off,inst_count,p.instances);
        validate_indices(p.indices,v_count);
        validate_indices(p.far_indices,fv_count);

        if (v_count > 0u && i_count > 0u && inst_count > 0u) {
            pack.prototypes.push_back(std::move(p));
        }
    }
    return pack;
}

SignPack load_sign_pack(const std::string& path) {
    SignPack pack;
    if(!std::filesystem::exists(path)) return pack;
    auto source=std::make_shared<ReadOnlyFile>();
    if(!source->open(path)) throw std::runtime_error("Cannot open FZSG: "+path);
    const auto bytes=source->bytes();
    if (bytes.size() < 16u) throw std::runtime_error("FZSG header truncated: " + path);
    if (std::memcmp(bytes.data(), "FZSG", 4) != 0) throw std::runtime_error("Invalid FZSG magic: " + path);

    auto read_u32 = [&](std::size_t off) -> std::uint32_t {
        std::uint32_t v = 0;
        std::memcpy(&v, bytes.data() + off, 4);
        return v;
    };
    auto read_u64 = [&](std::size_t off) -> std::uint64_t {
        std::uint64_t v = 0;
        std::memcpy(&v, bytes.data() + off, 8);
        return v;
    };

    const std::uint32_t version = read_u32(4);
    if (version != 1u) throw std::runtime_error("Unsupported FZSG version: " + std::to_string(version));
    const std::uint32_t expected_crc = read_u32(8);
    const std::uint32_t actual_crc = crc32_bytes(bytes.data() + 12u, bytes.size() - 12u);
    if (actual_crc != expected_crc) throw std::runtime_error("FZSG CRC32 mismatch: " + path);
    pack.crc32=expected_crc;

    const std::uint32_t group_count = read_u32(12);
    constexpr std::size_t kEntrySize = 48u; // 6 * u32 + 3 * u64 = 48
    if (16u + static_cast<std::size_t>(group_count) * kEntrySize > bytes.size()) {
        throw std::runtime_error("FZSG table truncated: " + path);
    }

    pack.groups.reserve(group_count);
    for (std::uint32_t i = 0; i < group_count; ++i) {
        const std::size_t base = 16u + static_cast<std::size_t>(i) * kEntrySize;
        SignGroupData g;
        g.width = read_u32(base + 0);
        g.height = read_u32(base + 4);
        g.layer_count = read_u32(base + 8);
        g.is_mask = (read_u32(base + 12) != 0u);
        const std::uint32_t v_count = read_u32(base + 16);
        const std::uint32_t i_count = read_u32(base + 20);
        const std::uint64_t pix_off = read_u64(base + 24);
        const std::uint64_t v_off = read_u64(base + 32);
        const std::uint64_t i_off = read_u64(base + 40);

        const std::size_t bpp = g.is_mask ? 1u : 4u;
        if (!g.width || !g.height || !g.layer_count || pix_off>bytes.size() ||
            g.width>(bytes.size()-pix_off)/g.height/g.layer_count/bpp)
            throw std::runtime_error("FZSG pixel data out of bounds: "+path);
        const auto layer_bytes=std::size_t(g.width)*g.height*bpp;
        if (((layer_bytes+3)&~std::size_t{3})>UINT32_MAX/g.layer_count)
            throw std::runtime_error("FZSG layer upload too large: "+path);
        // Keep a single immutable mapping until the last layer has been
        // staged. The transfer owns its bytes after that point.
        g.source=source;
        g.pixels=bytes.subspan(pix_off,layer_bytes*g.layer_count);
        read_slice(bytes,v_off,std::size_t(v_count)*15,g.vertices);
        read_slice(bytes,i_off,i_count,g.indices);
        validate_indices(g.indices,v_count);

        if (g.width > 0u && g.height > 0u && g.layer_count > 0u && i_count > 0u) {
            pack.groups.push_back(std::move(g));
        }
    }
    return pack;
}

} // namespace forzero
