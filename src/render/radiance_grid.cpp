#include "render/radiance_grid.hpp"
#include "render/mesh_pack.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace forzero {

namespace {

int floor_div(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

std::uint32_t clamp_u8_float(float v) {
    if (!(v > 0.0f)) return 0u;
    if (v >= 255.0f) return 255u;
    return static_cast<std::uint32_t>(v);
}

} // namespace

std::uint64_t RadianceGrid::pack_key(int x, int y, int z) {
    const std::uint64_t ux = static_cast<std::uint16_t>(x);
    const std::uint64_t uy = static_cast<std::uint16_t>(y);
    const std::uint64_t uz = static_cast<std::uint16_t>(z);
    return (uy << 32) | (uz << 16) | ux;
}

RadianceGrid RadianceGrid::prepare(const MeshPack& pack,const std::atomic_bool* cancelled,bool for_export) {
    if (pack.baked) throw std::logic_error("Baked map requires its paired light grid");
    RadianceGrid grid;
    for(const auto& sm:pack.submeshes) {
        if(sm.name.starts_with("bike_") || (sm.material_id!=0 && sm.material_id!=3)) continue;
        // Split only at triangle boundaries, preserving the original raster order.
        constexpr std::uint32_t batch=3*16384;
        for(std::uint32_t index=0;index<sm.index_count;) {
            if(cancelled && cancelled->load(std::memory_order_relaxed)) return {};
            const auto length=std::min(sm.index_count-index,batch);
            grid.rasterize(sm.vertices.data(),sm.vertex_count,sm.indices.data()+index,length,sm.material_id);
            index+=length;
        }
    }
    grid.add_lamps(pack.lamp_sites);
    grid.finish(for_export);
    return grid;
}

std::vector<std::uint64_t> RadianceGrid::page_keys() const {
    std::vector<std::uint64_t> result(pages_.size());
    for (auto [key,index]:pages_) result[index]=key;
    return result;
}

RadianceGrid RadianceGrid::from_packed(const std::vector<std::uint64_t>& keys,std::vector<std::uint32_t> words) {
    RadianceGrid grid;
    std::size_t cursor=keys.size()*kHeader;
    if(keys.size()>kMaxBricks || words.size()<cursor || words.size()>cursor+keys.size()*kVolume)
        throw std::runtime_error("Invalid baked grid size");
    grid.pages_.reserve(keys.size());
    for (std::size_t page=0;page<keys.size();++page) {
        if ((keys[page]>>48)!=0 || !grid.pages_.emplace(keys[page],std::uint32_t(page)).second)
            throw std::runtime_error("Invalid baked grid key");
        for(int layer=0;layer<kBrick;++layer) {
            const auto at=page*kHeader+layer*(1+kMasks);
            if(words[at]!=cursor) throw std::runtime_error("Invalid baked grid row");
            for(int i=1;i<=kMasks;++i) cursor+=std::popcount(words[at+i]);
        }
    }
    if(cursor!=words.size()) throw std::runtime_error("Invalid baked grid mask");
    grid.packed_=std::move(words);
    grid.finished_=true;
    return grid;
}

void RadianceGrid::clear() {
    preview_transfer.clear();
    pages_.clear();
    offsets_.clear();
    blocks_.clear();
    packed_.clear();
    rows_ = 0;
    samples_ = 0;
    occupied_ = 0;
    overflow_ = false;
    finished_ = false;
}

void RadianceGrid::discard() {
    offsets_.clear();
    blocks_.clear();
    packed_.clear();
    pages_.clear();
    rows_ = 0;
    occupied_ = 0;
    overflow_ = true;
}

void RadianceGrid::put(int x, int y, int z, std::uint32_t word) {
    if (overflow_) return;
    const int a = floor_div(x, kBrick);
    const int b = floor_div(y, kBrick);
    const int c = floor_div(z, kBrick);
    if (std::max({std::abs(a), std::abs(b), std::abs(c)}) >= 32768) return;
    const std::uint64_t id = pack_key(a, b, c);
    auto it = pages_.find(id);
    std::uint32_t index = 0;
    if (it == pages_.end()) {
        if (static_cast<int>(pages_.size()) >= kMaxBricks) {
            discard();
            return;
        }
        index = static_cast<std::uint32_t>(pages_.size());
        if (index % kBatch == 0u) {
            offsets_.emplace_back(static_cast<std::size_t>(kRowsPerBlock), 0u);
        }
        pages_.emplace(id, index);
    } else {
        index = it->second;
    }

    auto& table = offsets_[index / kBatch];
    const std::size_t slot = static_cast<std::size_t>(index % kBatch) * kSlice +
                             static_cast<std::size_t>(y - b * kBrick) * kBrick +
                             static_cast<std::size_t>(z - c * kBrick);
    std::int64_t row = static_cast<std::int64_t>(table[slot]) - 1;
    if (row < 0) {
        row = static_cast<std::int64_t>(rows_++);
        if (static_cast<std::uint32_t>(row) % kRowsPerBlock == 0u) {
            blocks_.emplace_back(static_cast<std::size_t>(kBatch) * kVolume, 0u);
        }
        table[slot] = static_cast<std::uint32_t>(row) + 1u;
    }

    auto& page = blocks_[static_cast<std::size_t>(row) / kRowsPerBlock];
    const std::size_t i = static_cast<std::size_t>(row % kRowsPerBlock) * kBrick +
                          static_cast<std::size_t>(x - a * kBrick);
    if ((page[i] >> 24) < (word >> 24)) {
        if (page[i] == 0u) ++occupied_;
        page[i] = word;
    }
}

void RadianceGrid::rasterize(
    const float* v,
    std::uint32_t vertex_count,
    const std::uint32_t* ix,
    std::uint32_t index_count,
    std::uint32_t material_id) {
    if (finished_ || overflow_) return;
    if (material_id != 0u && material_id != 3u) return; // solid (0) or foliage (3)
    if (!v || !ix || vertex_count == 0u || index_count < 3u) return;

    constexpr float kInvCell = 1.0f / static_cast<float>(kCell);
    constexpr float kFrontageOrigin = 32.0f;
    constexpr float kFamilyStride = 128.0f;
    constexpr int kFamilyBrickwork = 6;
    constexpr int kFamilyResidence = 12;

    for (std::uint32_t i = 0; i + 2u < index_count; i += 3u) {
        if (ix[i] >= vertex_count || ix[i + 1u] >= vertex_count || ix[i + 2u] >= vertex_count) continue;
        const std::size_t a = static_cast<std::size_t>(ix[i]) * 11u;
        const std::size_t b = static_cast<std::size_t>(ix[i + 1u]) * 11u;
        const std::size_t c = static_cast<std::size_t>(ix[i + 2u]) * 11u;
        const float x = v[a] * kInvCell;
        const float y = v[a + 1u] * kInvCell;
        const float z = v[a + 2u] * kInvCell;
        const float dx = v[b] * kInvCell - x;
        const float dy = v[b + 1u] * kInvCell - y;
        const float dz = v[b + 2u] * kInvCell - z;
        const float ex = v[c] * kInvCell - x;
        const float ey = v[c + 1u] * kInvCell - y;
        const float ez = v[c + 2u] * kInvCell - z;
        const float span = std::max({std::abs(dx), std::abs(dy), std::abs(dz), std::abs(ex), std::abs(ey), std::abs(ez)});
        if (samples_ > kMaxSamples) {
            discard();
            return;
        }
        const float cx = dy * ez - dz * ey;
        const float cy = dz * ex - dx * ez;
        const float cz = dx * ey - dy * ex;
        if (span > 0.5f && (cx * cx + cy * cy + cz * cz) < span * span * 0.0025f) continue;

        const int family = (v[a + 10u] <= -kFrontageOrigin)
            ? static_cast<int>(std::floor((v[a + 9u] + 0.0001f) / kFamilyStride))
            : -1;
        const std::uint32_t code = (material_id == 3u)
            ? 72u
            : (family == kFamilyResidence ? 224u : (family >= 0 && family != kFamilyBrickwork ? 200u : 156u));
        const std::uint32_t word = (code << 24)
            | clamp_u8_float(v[a + 6u] * 255.0f)
            | (clamp_u8_float(v[a + 7u] * 255.0f) << 8)
            | (clamp_u8_float(v[a + 8u] * 255.0f) << 16);

        if (span < 0.5f) {
            ++samples_;
            put(
                static_cast<int>(std::floor(x + (dx + ex) / 3.0f)),
                static_cast<int>(std::floor(y + (dy + ey) / 3.0f)),
                static_cast<int>(std::floor(z + (dz + ez) / 3.0f)),
                word);
        } else {
            const float sx = std::max({0.0f, dx, ex}) - std::min({0.0f, dx, ex});
            const float sy = std::max({0.0f, dy, ey}) - std::min({0.0f, dy, ey});
            const float sz = std::max({0.0f, dz, ez}) - std::min({0.0f, dz, ez});
            const std::size_t axis = (sx >= sy && sx >= sz) ? 0u : (sy >= sz ? 1u : 2u);
            std::size_t lo = a, mid = b, hi = c;
            if (v[lo + axis] > v[mid + axis]) std::swap(lo, mid);
            if (v[mid + axis] > v[hi + axis]) std::swap(mid, hi);
            if (v[lo + axis] > v[mid + axis]) std::swap(lo, mid);
            const int steps = std::max(1, std::min(kMaxEdgeSteps, static_cast<int>(std::ceil(std::max({sx, sy, sz}) * 1.15f))));
            for (int j = 0; j < steps; ++j) {
                const float t = (static_cast<float>(j) + 0.5f) / static_cast<float>(steps);
                const float point = v[lo + axis] + (v[hi + axis] - v[lo + axis]) * t;
                const std::size_t pivot = (point < v[mid + axis]) ? lo : hi;
                const float denom = v[mid + axis] - v[pivot + axis];
                const float u = (std::abs(denom) > 1e-6f) ? ((point - v[pivot + axis]) / denom) : 0.0f;
                const float px = v[lo] + (v[hi] - v[lo]) * t;
                const float py = v[lo + 1u] + (v[hi + 1u] - v[lo + 1u]) * t;
                const float pz = v[lo + 2u] + (v[hi + 2u] - v[lo + 2u]) * t;
                const float ax = v[pivot] + (v[mid] - v[pivot]) * u - px;
                const float ay = v[pivot + 1u] + (v[mid + 1u] - v[pivot + 1u]) * u - py;
                const float az = v[pivot + 2u] + (v[mid + 2u] - v[pivot + 2u]) * u - pz;
                const float max_a = std::max({std::abs(ax), std::abs(ay), std::abs(az)}) * kInvCell;
                const int across = std::max(1, std::min(kMaxEdgeSteps, static_cast<int>(std::ceil(max_a))));
                samples_ += across;
                for (int k = 0; k < across; ++k) {
                    const float f = (static_cast<float>(k) + 0.5f) / static_cast<float>(across);
                    put(
                        static_cast<int>(std::floor((px + ax * f) * kInvCell)),
                        static_cast<int>(std::floor((py + ay * f) * kInvCell)),
                        static_cast<int>(std::floor((pz + az * f) * kInvCell)),
                        word);
                }
            }
        }
        if (overflow_) return;
    }
}

void RadianceGrid::add_lamps(const std::vector<Vec3>& sites) {
    if (finished_ || overflow_) return;
    constexpr float kInvCell = 1.0f / static_cast<float>(kCell);
    for (const auto& site : sites) {
        if (overflow_) return;
        put(
            static_cast<int>(std::floor(site.x * kInvCell)),
            static_cast<int>(std::floor(site.y * kInvCell)),
            static_cast<int>(std::floor(site.z * kInvCell)),
            0xff428cffu);
    }
}

void RadianceGrid::finish(bool for_export) {
    if (finished_ || overflow_ || pages_.empty()) return;
    finished_ = true;
    const std::size_t staging_words = offsets_.size() * static_cast<std::size_t>(kRowsPerBlock) +
                                      blocks_.size() * static_cast<std::size_t>(kBatch) * kVolume;
    const std::size_t used_words = pages_.size() * static_cast<std::size_t>(kHeader) + occupied_;
    if (!for_export && used_words >= staging_words) return;

    packed_.assign(used_words, 0u);
    std::uint32_t cursor = static_cast<std::uint32_t>(pages_.size() * kHeader);
    for (std::uint32_t index = 0; index < static_cast<std::uint32_t>(pages_.size()); ++index) {
        const auto& table = offsets_[index / kBatch];
        for (int y = 0; y < kBrick; ++y) {
            const std::size_t at = static_cast<std::size_t>(index) * kHeader +
                                   static_cast<std::size_t>(y) * (1 + kMasks);
            const std::size_t start = static_cast<std::size_t>(index % kBatch) * kSlice +
                                      static_cast<std::size_t>(y) * kBrick;
            packed_[at] = cursor;
            for (int z = 0; z < kBrick; ++z) {
                const std::int64_t row = static_cast<std::int64_t>(table[start + static_cast<std::size_t>(z)]) - 1;
                if (row < 0) continue;
                const auto& page = blocks_[static_cast<std::size_t>(row) / kRowsPerBlock];
                const std::size_t base = static_cast<std::size_t>(row % kRowsPerBlock) * kBrick;
                for (int x = 0; x < kBrick; ++x) {
                    const std::uint32_t word = page[base + static_cast<std::size_t>(x)];
                    if (word == 0u) continue;
                    const int k = z * kBrick + x;
                    packed_[at + 1u + static_cast<std::size_t>(k >> 5)] |= (1u << (k & 31));
                    packed_[cursor++] = word;
                }
            }
        }
    }
    offsets_.clear();
    blocks_.clear();
}

void RadianceGrid::extract(int origin_x, int origin_y, int origin_z, std::uint8_t* out_rgba) const {
    if (!out_rgba) return;
    std::memset(out_rgba, 0, static_cast<std::size_t>(kAtlasEdge) * kAtlasEdge * 4u);
    if (!valid()) return;

    auto* dest = reinterpret_cast<std::uint32_t*>(out_rgba);
    const int x0 = floor_div(origin_x, kCell);
    const int y0 = floor_div(origin_y, kCell);
    const int z0 = floor_div(origin_z, kCell);

    for (int j = 0; j < kSlices; ++j) {
        const int by = floor_div(y0 + j, kBrick);
        const int layer = (y0 + j) - by * kBrick;
        const std::size_t base = static_cast<std::size_t>(j / kColumns) * kWidth * kAtlasEdge +
                                 static_cast<std::size_t>(j % kColumns) * kWidth;
        for (int k = 0; k < kWidth; k += kBrick) {
            for (int i = 0; i < kWidth; i += kBrick) {
                const auto it = pages_.find(pack_key(floor_div(x0 + i, kBrick), by, floor_div(z0 + k, kBrick)));
                if (it == pages_.end()) continue;
                const std::uint32_t index = it->second;
                if (!packed_.empty()) {
                    const std::size_t at = static_cast<std::size_t>(index) * kHeader +
                                           static_cast<std::size_t>(layer) * (1 + kMasks);
                    std::uint32_t cursor = packed_[at];
                    for (int m = 0; m < kMasks; ++m) {
                        std::uint32_t bits = packed_[at + 1u + static_cast<std::size_t>(m)];
                        while (bits != 0u) {
                            const int bit = std::countr_zero(bits);
                            const int pos = m * 32 + bit;
                            const std::size_t dst_idx = base +
                                static_cast<std::size_t>(k + pos / kBrick) * kAtlasEdge +
                                static_cast<std::size_t>(i + pos % kBrick);
                            dest[dst_idx] = packed_[cursor++];
                            bits &= (bits - 1u);
                        }
                    }
                    continue;
                }
                const auto& table = offsets_[index / kBatch];
                const std::size_t start = static_cast<std::size_t>(index % kBatch) * kSlice +
                                          static_cast<std::size_t>(layer) * kBrick;
                for (int r = 0; r < kBrick; ++r) {
                    const std::int64_t row = static_cast<std::int64_t>(table[start + static_cast<std::size_t>(r)]) - 1;
                    if (row < 0) continue;
                    const auto& page = blocks_[static_cast<std::size_t>(row) / kRowsPerBlock];
                    const std::size_t offset = static_cast<std::size_t>(row % kRowsPerBlock) * kBrick;
                    const std::size_t out = base + static_cast<std::size_t>(k + r) * kAtlasEdge + static_cast<std::size_t>(i);
                    for (int q = 0; q < kBrick; ++q) {
                        dest[out + static_cast<std::size_t>(q)] = page[offset + static_cast<std::size_t>(q)];
                    }
                }
            }
        }
    }
}

} // namespace forzero
