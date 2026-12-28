#pragma once

#include "gpu/upload.hpp"
#include <optional>

namespace forzero::gpu {

// Owns a replaceable group of buffers and textures on one submission queue.
// The device must outlive the scene, and the scene must outlive its candidates.
// Submit draws using old handles before installing a replacement on this thread.
// Submitted copies may outlive a candidate. The scene owns the bounded upload
// retirement queue, draining its page fences before releasing live resources.
class Scene {
    struct Resources {
        explicit Resources(SDL_GPUDevice* device) : device(device) {}
        ~Resources();
        void clear() noexcept;
        Resources(const Resources&) = delete;
        Resources& operator=(const Resources&) = delete;

        SDL_GPUDevice* device;
        std::vector<SDL_GPUBuffer*> buffers;
        std::vector<SDL_GPUTexture*> textures;
        std::size_t bytes = 0;
    };

public:
    explicit Scene(SDL_GPUDevice* device);
    // Logical size including generated mip levels, excluding driver overhead.
    std::size_t bytes() const { return live_.bytes; }
    std::size_t buffer_count() const { return live_.buffers.size(); }
    std::size_t texture_count() const { return live_.textures.size(); }

    // Destroy to cancel. Sources and row contexts are borrowed through the
    // last submission. Returned handles are borrowed from the candidate until
    // installation and then from the scene until its replacement or destruction.
    class Candidate {
    public:
        explicit Candidate(Scene& scene, std::size_t page_bytes = Upload::page_limit);
        SDL_GPUBuffer* buffer(SDL_GPUBufferUsageFlags usage, const void* source, std::size_t bytes);
        // Tightly packed R8 or RGBA8 UNORM, 2D or 2D array. More than one
        // level requests mip generation and requires color target usage.
        SDL_GPUTexture* texture(const SDL_GPUTextureCreateInfo& info, const std::uint8_t* pixels);
        SDL_GPUTexture* texture_rows(const SDL_GPUTextureCreateInfo& info, const void* context,
                                     Upload::RowWriter writer);

        // Blocking from the start reuses one page. Interactive submissions
        // use the Upload ring. Request any explicit wait before releasing
        // staging. A failed candidate
        // cannot be resumed or installed. Staging can be released as soon as
        // advance succeeds, or left until installation or cancellation.
        [[nodiscard]] bool advance(bool blocking = false, std::size_t slots = Upload::ring_size);
        bool ready() const { return state_ == State::Ready; }
        void release_staging() noexcept { if (ready()) upload_.reset(); }
        std::size_t bytes() const { return pending_.bytes; }
        std::size_t block_count() const { return upload_ ? upload_->block_count() : blocks_; }
        std::size_t staging_bytes() const { return staging_; }

    private:
        friend class Scene;
        Scene& scene_;
        Resources pending_;
        std::optional<Upload> upload_;
        enum class State { Building, Submitting, Ready, Failed, Installed };
        State state_ = State::Building;
        std::size_t blocks_ = 0, staging_ = 0;

        void begin_resource();
        SDL_GPUTexture* queue_texture(const SDL_GPUTextureCreateInfo& info, const void* source,
                                      Upload::RowWriter writer);
    };

    // Reject premature, failed, foreign and repeated installations. SDL
    // retires old resources when their last submitted use completes.
    void install(Candidate& candidate);

private:
    Resources live_;
    Upload::Retirement retirement_;
};

} // namespace forzero::gpu
