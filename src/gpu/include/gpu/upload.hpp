#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace forzero::gpu {

// Build a batch of independent destination resources. Sources and row contexts
// are borrowed through the last submission. Discard all destinations on error.
// The device must outlive this batch. Submit and draw on the same thread.
class Upload {
public:
    static constexpr Uint32 page_limit = 8u * 1024u * 1024u;
    static constexpr std::size_t ring_size = 3;

    // Keep the last submitted page fences alive after destroying a batch.
    // The queue owns no source data. Repeated serial batches may return
    // one completed page for the next batch of the same size. It must outlive the
    // batches and be destroyed before its device, on the submission thread.
    // collect() polls without waiting. On overflow we wait for one of the
    // previous two rings' fences. Destruction drains outstanding copies.
    class Retirement {
    public:
        explicit Retirement(SDL_GPUDevice* device) : device_(device) {}
        Retirement(const Retirement&) = delete;
        Retirement& operator=(const Retirement&) = delete;
        ~Retirement();
        void collect() noexcept;
        std::size_t pending() const { return count_; }
    private:
        friend class Upload;
        void add(SDL_GPUFence* fence) noexcept;
        SDL_GPUDevice* device_;
        std::array<SDL_GPUFence*, ring_size * 2> fences_{};
        std::size_t count_ = 0;
        SDL_GPUTransferBuffer* spare_ = nullptr;
        Uint32 serial_size_ = 0;
    };

    // Without a retirement queue the destructor waits for any unfinished
    // copies. A queue normally avoids this wait, including on cancellation.
    explicit Upload(SDL_GPUDevice* device, std::size_t page_bytes = page_limit, Retirement* retirement = nullptr);
    ~Upload();
    Upload(const Upload&) = delete;
    Upload& operator=(const Upload&) = delete;

    void write(SDL_GPUBuffer* dst, const void* src, std::size_t bytes);
    void texture(SDL_GPUTexture* dst, const std::uint8_t* pixels, Uint32 w, Uint32 h,
                 Uint32 layers, Uint32 bpp, bool mipmap);
    // Write count tightly packed rows starting at first_row = layer * h + y.
    // The destination pointer is valid only during this call.
    using RowWriter = void (*)(const void* context, std::uint8_t* dst, Uint32 first_row, Uint32 count);
    void texture_rows(SDL_GPUTexture* dst, const void* context, RowWriter writer,
                      Uint32 w, Uint32 h, Uint32 layers, Uint32 bpp, bool mipmap);

    // Seals the batch. Nonblocking calls submit up to three pages and report
    // whether all copies have been submitted. A signalled page can be
    // reused within the same call. Both finish methods and
    // advance(true) wait for completion on the GPU.
    // Nonblocking calls only use the first slots pages (1..ring_size).
    // Keep the same limit for the whole batch to bound peak allocation.
    [[nodiscard]] bool advance(bool blocking = false, std::size_t slots = ring_size);
    void finish() { (void)advance(true); }
    // Reuse one page for remaining submissions. Call before any advance()
    // to bound staging to a single page for the entire batch.
    void finish_serial() { (void)advance_pages(Mode::Serial, 1); }
    std::size_t block_count() const { return blocks_.size(); }
    std::size_t staging_bytes() const;

private:
    struct Page {
        SDL_GPUTransferBuffer* buffer = nullptr;
        SDL_GPUFence* fence = nullptr;
    };
    struct Copy {
        const void* data;
        Uint32 offset;
        SDL_GPUBufferRegion destination;
    };
    struct TextureCopy {
        const void* data;
        RowWriter writer;
        Uint32 offset, first_row, bytes;
        SDL_GPUTextureRegion destination;
    };
    struct Block {
        std::vector<Copy> copies;
        std::vector<TextureCopy> textures;
        std::vector<SDL_GPUTexture*> mipmaps;
        Uint32 used = 0;
    };
    SDL_GPUDevice* device_;
    Retirement* retirement_;
    const Uint32 size_;
    std::array<Page, ring_size> pages_{};
    std::vector<Block> blocks_;
    std::size_t current_ = 0;
    bool recycle_ = false;
    enum class State { Building, Sealed, Invalid };
    State state_ = State::Building;

    enum class Mode { Nonblocking, Blocking, Serial };
    bool advance_pages(Mode mode, std::size_t slots);
    Block& reserve(Uint32 minimum);
    void queue_texture(SDL_GPUTexture* dst, const void* data, RowWriter writer,
                       Uint32 w, Uint32 h, Uint32 layers, Uint32 bpp, bool mipmap);
    bool available(Page& page, bool blocking);
    void submit(Page& page, const Block& block);
};

} // namespace forzero::gpu
