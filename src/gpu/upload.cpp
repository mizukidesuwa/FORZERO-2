#include "gpu/upload.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace forzero::gpu {
namespace {
void require(bool ok) {
    if (!ok) throw std::runtime_error(std::string("GPU upload failed: ") + SDL_GetError());
}

Uint32 align4(Uint32 n) { return (n + 3u) & ~3u; }

void wait_and_release(SDL_GPUDevice* device, SDL_GPUFence* fence) noexcept {
    if (!SDL_WaitForGPUFences(device, true, &fence, 1))
        SDL_LogError(SDL_LOG_CATEGORY_GPU, "GPU upload completion failed: %s", SDL_GetError());
    SDL_ReleaseGPUFence(device, fence);
}
} // namespace

Upload::Retirement::~Retirement() {
    if (spare_) SDL_ReleaseGPUTransferBuffer(device_, spare_);
    for (std::size_t i=0; i<count_; ++i) wait_and_release(device_, fences_[i]);
}

void Upload::Retirement::collect() noexcept {
    std::size_t live = 0;
    for (std::size_t i=0; i<count_; ++i) {
        if (SDL_QueryGPUFence(device_, fences_[i])) SDL_ReleaseGPUFence(device_, fences_[i]);
        else fences_[live++] = fences_[i];
    }
    count_ = live;
}

void Upload::Retirement::add(SDL_GPUFence* fence) noexcept {
    // Bounded back-pressure on repeated cancellations without a frame
    // in between. Never wait for unrelated GPU work or idle the device.
    if (count_ == fences_.size()) {
        wait_and_release(device_, fences_.front());
        std::move(fences_.begin()+1, fences_.end(), fences_.begin());
        --count_;
    }
    fences_[count_++] = fence;
}

Upload::Upload(SDL_GPUDevice* device, std::size_t page_bytes, Retirement* retirement)
    : device_(device), retirement_(retirement), size_(Uint32(std::min<std::size_t>(page_bytes, page_limit))) {
    if (retirement && retirement->device_ != device) throw std::invalid_argument("Foreign upload retirement queue");
    if (!device || !size_ || (page_bytes & 3u))
        throw std::invalid_argument("GPU upload requires a device and a nonempty, four-byte-aligned page");
}

Upload::~Upload() {
    // Only fully completed serial batches can return a page. A cancelled
    // upload or a nonblocking submission still follows normal retirement.
    if (recycle_ && state_ == State::Sealed && !retirement_->spare_ &&
        retirement_->serial_size_ == size_ && !pages_[0].fence) {
        retirement_->spare_ = pages_[0].buffer;
        pages_[0].buffer = nullptr;
    }
    // SDL's Vulkan backend may immediately reset a released fence on its
    // next submission. Do not release a fence still in use by the queue.
    if (retirement_) retirement_->collect();
    for (auto& page : pages_) {
        if (page.fence) {
            if (SDL_QueryGPUFence(device_, page.fence)) SDL_ReleaseGPUFence(device_, page.fence);
            else if (retirement_) retirement_->add(page.fence);
            else wait_and_release(device_, page.fence);
        }
        if (page.buffer) SDL_ReleaseGPUTransferBuffer(device_, page.buffer);
    }
}

std::size_t Upload::staging_bytes() const {
    return size_ * std::count_if(pages_.begin(), pages_.end(), [](const Page& p) { return p.buffer != nullptr; });
}

Upload::Block& Upload::reserve(Uint32 minimum) {
    if (blocks_.empty() || size_ - blocks_.back().used < minimum) blocks_.emplace_back();
    return blocks_.back();
}

void Upload::write(SDL_GPUBuffer* dst, const void* src, std::size_t bytes) {
    if (state_ != State::Building) throw std::logic_error("GPU upload is closed");
    if (!dst || !src || !bytes || bytes > UINT32_MAX)
        throw std::invalid_argument("Invalid buffer upload");
    // A partial plan (e.g. allocation failure) must never be submitted.
    state_ = State::Invalid;
    Uint32 offset = 0;
    while (offset < bytes) {
        auto& block = reserve(1);
        const auto count = std::min(Uint32(bytes) - offset, size_ - block.used);
        block.copies.push_back({static_cast<const std::uint8_t*>(src) + offset, block.used, {dst, offset, count}});
        offset += count;
        block.used += count;
    }
    state_ = State::Building;
}

void Upload::texture(SDL_GPUTexture* dst, const std::uint8_t* pixels, Uint32 w, Uint32 h,
                     Uint32 layers, Uint32 bpp, bool mipmap) {
    queue_texture(dst, pixels, nullptr, w, h, layers, bpp, mipmap);
}

void Upload::texture_rows(SDL_GPUTexture* dst, const void* context, RowWriter writer,
                          Uint32 w, Uint32 h, Uint32 layers, Uint32 bpp, bool mipmap) {
    if (!writer) throw std::invalid_argument("Missing texture row writer");
    queue_texture(dst, context, writer, w, h, layers, bpp, mipmap);
}

void Upload::queue_texture(SDL_GPUTexture* dst, const void* data, RowWriter writer,
                           Uint32 w, Uint32 h, Uint32 layers, Uint32 bpp, bool mipmap) {
    if (state_ != State::Building) throw std::logic_error("GPU upload is closed");
    if (!dst || !data || !w || !h || !layers || !bpp || w > size_ / bpp ||
        layers > UINT32_MAX / h || layers * h > std::numeric_limits<std::size_t>::max() / (w * bpp))
        throw std::invalid_argument("Invalid texture upload");
    state_ = State::Invalid;
    const Uint32 row = w * bpp;
    // A preceding buffer may end in a 16-bit index. Align the texture start
    // before computing how many complete rows fit in the remaining page.
    if (!blocks_.empty()) blocks_.back().used = align4(blocks_.back().used);
    for (Uint32 layer = 0; layer < layers; ++layer) {
        for (Uint32 y = 0; y < h;) {
            auto& block = reserve(row);
            const auto rows = std::min(h - y, (size_ - block.used) / row);
            const auto first = layer * h + y;
            const auto bytes = rows * row;
            const void* source = writer ? data : static_cast<const std::uint8_t*>(data) + std::size_t(first) * row;
            block.textures.push_back({source, writer, block.used, first, bytes, {dst, 0, layer, 0, y, 0, w, rows, 1}});
            y += rows;
            block.used += align4(bytes);
        }
    }
    if (mipmap) blocks_.back().mipmaps.push_back(dst);
    state_ = State::Building;
}

bool Upload::available(Page& page, bool blocking) {
    if (!page.fence) return true;
    if (blocking) require(SDL_WaitForGPUFences(device_, true, &page.fence, 1));
    else if (!SDL_QueryGPUFence(device_, page.fence)) return false;
    SDL_ReleaseGPUFence(device_, page.fence);
    page.fence = nullptr;
    return true;
}

void Upload::submit(Page& page, const Block& block) {
    if (!page.buffer) {
        const SDL_GPUTransferBufferCreateInfo info{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size_, 0};
        page.buffer = SDL_CreateGPUTransferBuffer(device_, &info);
        require(page.buffer);
    }
    auto* mapped = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device_, page.buffer, false));
    require(mapped);
    for (const auto& c : block.copies) std::memcpy(mapped + c.offset, c.data, c.destination.size);
    try {
        for (const auto& c : block.textures) {
            if (c.writer) c.writer(c.data, mapped + c.offset, c.first_row, c.destination.h);
            else std::memcpy(mapped + c.offset, c.data, c.bytes);
        }
    } catch (...) {
        SDL_UnmapGPUTransferBuffer(device_, page.buffer);
        throw;
    }
    SDL_UnmapGPUTransferBuffer(device_, page.buffer);
    auto* cmd = SDL_AcquireGPUCommandBuffer(device_);
    require(cmd);
    auto* pass = SDL_BeginGPUCopyPass(cmd);
    if (!pass) {
        SDL_CancelGPUCommandBuffer(cmd);
        throw std::runtime_error("Cannot begin GPU upload pass");
    }
    for (const auto& copy : block.copies) {
        const SDL_GPUTransferBufferLocation src{page.buffer, copy.offset};
        SDL_UploadToGPUBuffer(pass, &src, &copy.destination, false);
    }
    for (const auto& copy : block.textures) {
        const auto& r = copy.destination;
        const SDL_GPUTextureTransferInfo src{page.buffer, copy.offset, r.w, r.h};
        SDL_UploadToGPUTexture(pass, &src, &r, false);
    }
    SDL_EndGPUCopyPass(pass);
    for (auto* texture : block.mipmaps) SDL_GenerateMipmapsForGPUTexture(cmd, texture);
    page.fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    require(page.fence);
}

bool Upload::advance(bool blocking, std::size_t slots) {
    if (!slots || slots > ring_size) throw std::invalid_argument("Invalid upload page count");
    return advance_pages(blocking ? Mode::Blocking : Mode::Nonblocking, slots);
}

bool Upload::advance_pages(Mode mode, std::size_t slots) {
    if (state_ == State::Invalid) throw std::logic_error("Cannot resume a failed GPU upload");
    if (retirement_ && state_ == State::Building && !blocks_.empty()) {
        // Skip one-shot loads. Never retain a spare alongside interactive
        // staging or when the requested page budget changes.
        recycle_ = mode == Mode::Serial && retirement_->serial_size_ == size_;
        retirement_->serial_size_ = mode == Mode::Serial ? size_ : 0;
        if (retirement_->spare_) {
            if (recycle_) pages_[0].buffer = retirement_->spare_;
            else SDL_ReleaseGPUTransferBuffer(device_, retirement_->spare_);
            retirement_->spare_ = nullptr;
        }
    }
    const bool blocking = mode != Mode::Nonblocking;
    // Keep texture order (mips follow the last row), but move independent
    // buffer copies after expensive mip generation in long interactive loads.
    if (!blocking && state_ == State::Building && blocks_.size() > ring_size) {
        const auto textures = std::find_if(blocks_.begin(), blocks_.end(),
                                           [](const Block& b) { return !b.textures.empty(); });
        if (textures != blocks_.end()) {
            const auto n = std::min(ring_size, std::size_t(textures - blocks_.begin()) / 2);
            std::rotate(textures - n, textures, blocks_.end());
        }
    }
    // On callback or submission failure, never resume from a partially copied page.
    state_ = State::Invalid;
    const auto limit = blocking ? blocks_.size() : std::min(blocks_.size(), current_ + ring_size);
    while (current_ < limit) {
        // Submission budget and live page count are independent. While the
        // CPU filled page 1, the queue may already have consumed page 0.
        // Try existing lower slots before allocating another transfer buffer.
        auto page = pages_.begin();
        if (blocking) {
            if (mode != Mode::Serial) page += current_ % ring_size;
            available(*page, true);
        } else {
            const auto end = page + slots;
            page = std::find_if(page, end, [this](Page& p) { return available(p, false); });
            if (page == end) break;
        }
        submit(*page, blocks_[current_]);
        ++current_;
    }
    if (blocking) for (auto& page : pages_) available(page, true);
    state_ = State::Sealed;
    return current_ == blocks_.size();
}

} // namespace forzero::gpu
