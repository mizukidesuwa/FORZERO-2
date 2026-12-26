#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace forzero {

// A view into an immutable packaged asset, valid for the owner's lifetime.
// File descriptors/handles are closed as soon as a view has been acquired.
class ReadOnlyFile {
public:
    bool open(const std::filesystem::path& path);
    bool open_buffered(const std::filesystem::path& path);
    bool mapped() const { return bool(mapped_); }
    const std::uint8_t* data() const { return mapped_?mapped_.get():buffer_.data(); }
    std::size_t size() const { return mapped_?mapped_.get_deleter().size:buffer_.size(); }
    std::span<const std::uint8_t> bytes() const { return {data(),size()}; }

private:
    struct Unmap {
        std::size_t size;
        void operator()(const std::uint8_t* view) const noexcept;
    };
    std::unique_ptr<const std::uint8_t,Unmap> mapped_{nullptr,Unmap{0}};
    std::vector<std::uint8_t> buffer_;
};
} // namespace forzero
