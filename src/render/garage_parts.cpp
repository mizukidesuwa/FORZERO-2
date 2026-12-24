#include "render/garage_parts.hpp"
#include "core/crc32.hpp"
#include "core/read_only_file.hpp"

#include <cstring>
#include <stdexcept>

namespace forzero {

void GarageParts::select(const std::string& finish,double expected_crc,const std::filesystem::path& folder) {
    const auto path=folder/(finish+".fzpt");
    const bool variant=finish!="classic" && finish!="shared" && std::filesystem::exists(path);
    const auto source=variant?"classic":finish;
    const auto mesh=folder/(source+".fzms");
    auto [it,inserted]=models_.try_emplace(mesh,mesh.string());
    const auto& pack=it->second.layout();
    if (pack.map_id!="garage" || pack.map_revision!=source || (!variant && expected_crc!=pack.crc32))
        throw std::runtime_error("Mismatched bike package: "+finish);
    std::vector<ColourChange> changes;
    if (variant) {
        ReadOnlyFile file;
        constexpr std::size_t header=52;
        static_assert(sizeof(ColourChange)==24);
        if (!file.open(path) || file.size()<header || (file.size()-header)%sizeof(ColourChange))
            throw std::runtime_error("Invalid paint table size: "+finish);
        const auto* data=file.data();
        auto u32=[&](int pos) {
            std::uint32_t value;
            std::memcpy(&value,data+pos,4);
            return value;
        };
        std::string id(reinterpret_cast<const char*>(data+20),32);
        if (std::memcmp(data,"FZPT",4) || u32(4)!=1 || u32(8)!=crc32_bytes(data+12,file.size()-12) ||
            u32(12)!=pack.crc32 || u32(16)!=expected_crc || id.substr(0,id.find('\0'))!=finish)
            throw std::runtime_error("Mismatched paint table: "+finish);
        changes.resize((file.size()-header)/sizeof(ColourChange));
        if (!changes.empty()) std::memcpy(changes.data(),data+header,file.size()-header);
    }
    model_=mesh;
    changes_=std::move(changes);
}

SubmeshData GarageParts::part(std::size_t index) {
    auto result=models_.at(model_).part(index);
    if (!changes_.empty()) {
        for (std::size_t i=6;i<result.vertices.size();i+=11) {
            auto* rgb=result.vertices.data()+i;
            for (const auto& c:changes_) if (!std::memcmp(rgb,c.from.data(),12)) {
                std::memcpy(rgb,c.to.data(),12);
                break;
            }
        }
    }
    return result;
}
} // namespace forzero
