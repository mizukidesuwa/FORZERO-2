#pragma once

#include "core/crc32.hpp"
#include "core/read_only_file.hpp"
#include "render/radiance_grid.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>

namespace forzero {

namespace transfer_file {
inline constexpr std::uint32_t version=1;
struct Header {
    char magic[4];
    std::uint32_t format,crc,mesh_crc;
    char id[32],revision[32];
    std::uint32_t pages,words;
};
static_assert(sizeof(Header)==88 && std::endian::native==std::endian::little);
}

// The map owns the input identity. Only the optional transfer volume lives here.
// A missing or stale cache must never prevent the base lighting pass.
class TransferCache {
public:
    enum class Status { Missing, Ready, Unsupported, Invalid, Mismatch };
    Status status() const { return status_; }
    bool valid() const { return status_==Status::Ready; }

    void load(const std::string& map,const std::string& revision,std::uint32_t mesh_crc) {
        *this={};
        if(map.empty() || map.size()>32 ||
           map.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_")!=std::string::npos)
            return;
        load_file("assets/maps/"+map+"/scene.fztr",map,revision,mesh_crc);
    }

    void load_file(const std::filesystem::path& path,const std::string& map,
                   const std::string& revision,std::uint32_t mesh_crc,
                   std::size_t page_limit=RadianceGrid::kMaxBricks) {
        *this={};
        std::error_code ec;
        const auto type=std::filesystem::symlink_status(path,ec);
        if(type.type()==std::filesystem::file_type::not_found) return;
        status_=Status::Invalid;
        if(ec || !std::filesystem::is_regular_file(type)) return;
        const auto size=std::filesystem::file_size(path,ec);
        const auto limit=sizeof(transfer_file::Header)+
            std::min<std::size_t>(page_limit,RadianceGrid::kMaxBricks)*(8+4*(RadianceGrid::kHeader+RadianceGrid::kVolume));
        if(ec || size<sizeof(transfer_file::Header) || size>limit) return;
        ReadOnlyFile file;
        if(!file.open(path)) return;
        decode(file.bytes(),map,revision,mesh_crc);
    }

    void decode(std::span<const std::uint8_t> bytes,const std::string& map,
                const std::string& revision,std::uint32_t mesh_crc) {
        using Grid=RadianceGrid;
        grid_={};
        status_=Status::Invalid;
        transfer_file::Header h{};
        if(bytes.size()<sizeof h) return;
        std::memcpy(&h,bytes.data(),sizeof h);
        if(std::memcmp(h.magic,"FZTR",4)) return;
        if(h.format!=transfer_file::version) {status_=Status::Unsupported; return;}
        if(!h.pages || h.pages>Grid::kMaxBricks || h.words<=h.pages*Grid::kHeader ||
           h.words>h.pages*(Grid::kHeader+Grid::kVolume) ||
           bytes.size()!=sizeof h+8*h.pages+4*h.words ||
           crc32_bytes(bytes.data()+12,bytes.size()-12)!=h.crc) return;
        auto matches=[](const char* id,const std::string& name) {
            return !name.empty() && name.size()<=32 &&
                !std::memcmp(id,name.data(),name.size()) && (name.size()==32 || !id[name.size()]);
        };
        if(h.mesh_crc!=mesh_crc || !matches(h.id,map) || !matches(h.revision,revision)) {
            status_=Status::Mismatch;
            return;
        }
        std::vector<std::uint64_t> keys(h.pages);
        std::vector<std::uint32_t> words(h.words);
        std::memcpy(keys.data(),bytes.data()+sizeof h,8*h.pages);
        std::memcpy(words.data(),bytes.data()+sizeof h+8*h.pages,4*h.words);
        for(auto i=h.pages*Grid::kHeader;i<h.words;++i)
            for(unsigned shift=0;shift<32;shift+=8)
                if(!std::uint8_t(words[i]>>shift)) return;
        try {
            grid_=Grid::from_packed(keys,std::move(words));
            status_=Status::Ready;
        } catch(const std::runtime_error&) {
            // Bad page masks or offsets. Leave the empty grid intact.
        }
    }

    // Same snapping and atlas as RadianceGrid. Zero = no sample. The four
    // 1..255 channels encode visibility to +X, -X, +Z and -Z.
    void extract(int x,int y,int z,std::uint8_t* rgba) const {
        grid_.extract(x,y,z,rgba);
    }

private:
    Status status_=Status::Missing;
    RadianceGrid grid_;
};

// At most one preview job and one previous solution per renderer. A completed
// job may be adopted once on an explicit camera cut or on the next load.
class TransferQueue {
public:
    TransferQueue();
    ~TransferQueue();
    TransferQueue(const TransferQueue&)=delete;
    TransferQueue& operator=(const TransferQueue&)=delete;
    void load(TransferCache& cache,const std::string& map,const std::string& revision,
              std::uint32_t mesh_crc,const RadianceGrid& source);
    // The client chooses a writable location. Never derive it from a map path or ID.
    void set_storage(const std::filesystem::path& root) {
        trim();
        storage_=root.empty()?root:root/".transfer-light";
    }
    void cancel();
    void trim();
    bool pending() const;
    bool prepared() const;
    bool adopt_on_cut(TransferCache& cache,const std::string& map,const std::string& revision,
                      std::uint32_t crc,double speed);
    void advance(Vec3 position,double heading,double speed);
private:
    struct State;
    std::unique_ptr<State> state_;
    std::filesystem::path storage_;
};

} // namespace forzero
