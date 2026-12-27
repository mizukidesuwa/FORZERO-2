#include "gpu/scene.hpp"
#include <algorithm>
#include <bit>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace forzero::gpu {

Scene::Resources::~Resources() { clear(); }

void Scene::Resources::clear() noexcept {
    for (auto* buffer : buffers) if (buffer) SDL_ReleaseGPUBuffer(device, buffer);
    for (auto* texture : textures) if (texture) SDL_ReleaseGPUTexture(device, texture);
    buffers.clear();
    textures.clear();
    bytes = 0;
}

Scene::Scene(SDL_GPUDevice* device) : live_(device), retirement_(device) {
    if (!device) throw std::invalid_argument("GPU scene requires a device");
}

Scene::Candidate::Candidate(Scene& scene, std::size_t page_bytes)
    : scene_(scene), pending_(scene.live_.device),
      upload_(std::in_place, pending_.device, page_bytes, &scene.retirement_) {}

void Scene::Candidate::begin_resource() {
    if (state_ != State::Building) throw std::logic_error("GPU scene candidate is closed");
    // Any exception during creation or queuing invalidates the whole batch.
    state_ = State::Failed;
}

SDL_GPUBuffer* Scene::Candidate::buffer(SDL_GPUBufferUsageFlags usage, const void* source, std::size_t bytes) {
    begin_resource();
    if (!usage || !source || !bytes || bytes > UINT32_MAX ||
        bytes > std::numeric_limits<std::size_t>::max() - pending_.bytes)
        throw std::invalid_argument("Invalid scene buffer");
    const SDL_GPUBufferCreateInfo info{usage, Uint32(bytes), 0};
    // Allocate the ownership slot first, so even allocation failure is safe.
    auto& result = pending_.buffers.emplace_back(nullptr);
    result = SDL_CreateGPUBuffer(pending_.device, &info);
    if (!result) throw std::runtime_error(std::string("Scene buffer: ") + SDL_GetError());
    upload_->write(result, source, bytes);
    pending_.bytes += bytes;
    state_ = State::Building;
    return result;
}

SDL_GPUTexture* Scene::Candidate::texture(const SDL_GPUTextureCreateInfo& info, const std::uint8_t* pixels) {
    begin_resource();
    return queue_texture(info, pixels, nullptr);
}

SDL_GPUTexture* Scene::Candidate::texture_rows(const SDL_GPUTextureCreateInfo& info, const void* context,
                                               Upload::RowWriter writer) {
    begin_resource();
    if (!writer) throw std::invalid_argument("Missing scene texture row writer");
    return queue_texture(info, context, writer);
}

SDL_GPUTexture* Scene::Candidate::queue_texture(const SDL_GPUTextureCreateInfo& info, const void* source,
                                                Upload::RowWriter writer) {
    const Uint32 layers = info.layer_count_or_depth;
    const bool mipmap = info.num_levels > 1;
    if (!source || !info.width || !info.height || !layers || !info.num_levels ||
        (info.type != SDL_GPU_TEXTURETYPE_2D && info.type != SDL_GPU_TEXTURETYPE_2D_ARRAY) ||
        (info.type == SDL_GPU_TEXTURETYPE_2D && layers != 1) ||
        info.sample_count != SDL_GPU_SAMPLECOUNT_1 ||
        (info.format != SDL_GPU_TEXTUREFORMAT_R8_UNORM && info.format != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM) ||
        info.num_levels > unsigned(std::bit_width(std::max(info.width, info.height))) ||
        (mipmap && !(info.usage & SDL_GPU_TEXTUREUSAGE_COLOR_TARGET)))
        throw std::invalid_argument("Invalid scene texture");
    const Uint32 bpp = info.format == SDL_GPU_TEXTUREFORMAT_R8_UNORM ? 1u : 4u;
    auto total = pending_.bytes;
    for (Uint32 level = 0; level < info.num_levels; ++level) {
        const auto width = std::max(1u, info.width >> level);
        const auto height = std::max(1u, info.height >> level);
        if (width > (std::numeric_limits<std::size_t>::max() - total) / bpp / layers / height)
            throw std::overflow_error("Scene texture size overflow");
        total += std::size_t(width) * height * layers * bpp;
    }
    auto& result = pending_.textures.emplace_back(nullptr);
    result = SDL_CreateGPUTexture(pending_.device, &info);
    if (!result) throw std::runtime_error(std::string("Scene texture: ") + SDL_GetError());
    if (writer)
        upload_->texture_rows(result, source, writer, info.width, info.height, layers, bpp, mipmap);
    else
        upload_->texture(result, static_cast<const std::uint8_t*>(source), info.width, info.height, layers, bpp, mipmap);
    pending_.bytes = total;
    state_ = State::Building;
    return result;
}

bool Scene::Candidate::advance(bool blocking, std::size_t slots) {
    if (ready() && !blocking) return true;
    if (ready() && !upload_) throw std::logic_error("Cannot wait after releasing staging");
    if (!ready() && state_ != State::Building && state_ != State::Submitting)
        throw std::logic_error("Cannot submit invalid GPU scene candidate");
    state_ = State::Failed;
    bool submitted = true;
    if (blocking) upload_->finish_serial();
    else submitted = upload_->advance(false, slots);
    blocks_ = upload_->block_count();
    staging_ = upload_->staging_bytes();
    state_ = submitted ? State::Ready : State::Submitting;
    return submitted;
}

void Scene::install(Candidate& candidate) {
    if (&candidate.scene_ != this || !candidate.ready())
        throw std::logic_error("GPU scene candidate is not ready for this scene");
    candidate.release_staging();
    auto& previous = candidate.pending_;
    live_.buffers.swap(previous.buffers);
    live_.textures.swap(previous.textures);
    std::swap(live_.bytes, previous.bytes);
    candidate.state_ = Candidate::State::Installed;
    previous.clear();
}

} // namespace forzero::gpu
