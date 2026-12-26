#include "render/map_extras.hpp"

#include "core/binary_reader.hpp"
#include "core/crc32.hpp"
#include "core/read_only_file.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <stdexcept>

namespace forzero {

namespace {

// Both roadside formats checksum the count and payload, starting at byte 12.
std::uint32_t read_table_header(std::span<const std::uint8_t> bytes, const char (&magic)[5],
                                std::size_t entry_size, const std::string& path, std::uint32_t& crc) {
    const std::string format(magic);
    if (bytes.size() < 16u) throw std::runtime_error(format + " header truncated: " + path);
    if (std::memcmp(bytes.data(), magic, 4) != 0) throw std::runtime_error("Invalid " + format + " magic: " + path);
    const BinaryReader r(bytes);
    const auto version = r.at<std::uint32_t>(4);
    if (version != 1u) throw std::runtime_error("Unsupported " + format + " version: " + std::to_string(version));
    crc = r.at<std::uint32_t>(8);
    if (crc32_bytes(bytes.data() + 12u, bytes.size() - 12u) != crc)
        throw std::runtime_error(format + " CRC32 mismatch: " + path);
    const auto count = r.at<std::uint32_t>(12);
    if (count > (bytes.size() - 16u) / entry_size) throw std::runtime_error(format + " table truncated: " + path);
    return count;
}

template<class T>
void read_slice(const BinaryReader& r, std::uint64_t offset, std::uint64_t count, std::vector<T>& dst) {
    // Empty optional buffers have no meaningful offset in FZPR/FZSG.
    if (count) dst = r.array_at<T>(offset, count);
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
    constexpr std::size_t kEntrySize = 112u; // 32 + 4 + 12 + 20 + 40 + 4 pad = 112
    const auto proto_count = read_table_header(bytes, "FZPR", kEntrySize, path, pack.crc32);
    const BinaryReader r(bytes, "Roadside data outside package");

    pack.prototypes.reserve(proto_count);
    for (std::uint32_t i = 0; i < proto_count; ++i) {
        const std::size_t base = 16u + static_cast<std::size_t>(i) * kEntrySize;
        PropPrototypeData p;
        p.name = r.cstr_at(base, 32);
        p.flags = r.at<std::uint32_t>(base + 32);
        p.radius = r.at<float>(base + 36);
        p.bottom = r.at<float>(base + 40);
        p.top = r.at<float>(base + 44);
        const std::uint32_t v_count = r.at<std::uint32_t>(base + 48);
        const std::uint32_t i_count = r.at<std::uint32_t>(base + 52);
        const std::uint32_t fv_count = r.at<std::uint32_t>(base + 56);
        const std::uint32_t fi_count = r.at<std::uint32_t>(base + 60);
        const std::uint32_t inst_count = r.at<std::uint32_t>(base + 64);
        // base + 68 is u32 reserved pad
        const std::uint64_t v_off = r.at<std::uint64_t>(base + 72);
        const std::uint64_t i_off = r.at<std::uint64_t>(base + 80);
        const std::uint64_t fv_off = r.at<std::uint64_t>(base + 88);
        const std::uint64_t fi_off = r.at<std::uint64_t>(base + 96);
        const std::uint64_t inst_off = r.at<std::uint64_t>(base + 104);

        read_slice(r,v_off,std::uint64_t(v_count)*11,p.vertices);
        read_slice(r,i_off,i_count,p.indices);
        read_slice(r,fv_off,std::uint64_t(fv_count)*11,p.far_vertices);
        read_slice(r,fi_off,fi_count,p.far_indices);
        read_slice(r,inst_off,inst_count,p.instances);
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
    constexpr std::size_t kEntrySize = 48u; // 6 * u32 + 3 * u64 = 48
    const auto group_count = read_table_header(bytes, "FZSG", kEntrySize, path, pack.crc32);
    const BinaryReader r(bytes, "Roadside data outside package");

    pack.groups.reserve(group_count);
    for (std::uint32_t i = 0; i < group_count; ++i) {
        const std::size_t base = 16u + static_cast<std::size_t>(i) * kEntrySize;
        SignGroupData g;
        g.width = r.at<std::uint32_t>(base + 0);
        g.height = r.at<std::uint32_t>(base + 4);
        g.layer_count = r.at<std::uint32_t>(base + 8);
        g.is_mask = (r.at<std::uint32_t>(base + 12) != 0u);
        const std::uint32_t v_count = r.at<std::uint32_t>(base + 16);
        const std::uint32_t i_count = r.at<std::uint32_t>(base + 20);
        const std::uint64_t pix_off = r.at<std::uint64_t>(base + 24);
        const std::uint64_t v_off = r.at<std::uint64_t>(base + 32);
        const std::uint64_t i_off = r.at<std::uint64_t>(base + 40);

        const std::size_t bpp = g.is_mask ? 1u : 4u;
        if (!g.width || !g.height || !g.layer_count || pix_off>bytes.size() ||
            g.width>(bytes.size()-pix_off)/g.height/g.layer_count/bpp)
            throw std::runtime_error("FZSG pixel data out of bounds: "+path);
        const auto layer_bytes=std::size_t(g.width)*g.height*bpp;
        if (layer_bytes > ((UINT32_MAX / g.layer_count) & ~3u))
            throw std::runtime_error("FZSG layer upload too large: "+path);
        // Keep a single immutable mapping until the last layer has been
        // staged. The transfer owns its bytes after that point.
        g.source=source;
        g.pixels=bytes.subspan(pix_off,layer_bytes*g.layer_count);
        read_slice(r,v_off,std::uint64_t(v_count)*15,g.vertices);
        read_slice(r,i_off,i_count,g.indices);
        validate_indices(g.indices,v_count);

        if (g.width > 0u && g.height > 0u && g.layer_count > 0u && i_count > 0u) {
            pack.groups.push_back(std::move(g));
        }
    }
    return pack;
}

} // namespace forzero
