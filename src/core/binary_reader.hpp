#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace forzero {

// Borrows immutable, little-endian bytes and the diagnostic string. Recreate
// the reader if the owner resizes its buffer. Only take() returns a view.
class BinaryReader {
    static_assert(std::endian::native == std::endian::little);
    using Bytes = std::span<const std::uint8_t>;

public:
    explicit BinaryReader(Bytes bytes, const char* truncated = "Truncated binary data")
        : bytes_(bytes), truncated_(truncated) {}

    std::size_t remaining() const { return bytes_.size() - pos_; }

    Bytes take(std::size_t count, std::size_t width = 1) {
        const auto part = slice(pos_, count, width);
        pos_ += part.size();
        return part;
    }

    void skip(std::size_t length) { take(length); }

    // Absolute offsets do not move the cursor. Disk offsets stay 64-bit
    // until bounds checks succeed, including on a 32-bit host.
    template<class T> T at(std::uint64_t offset) const {
        static_assert(std::is_trivially_copyable_v<T>);
        T value;
        std::memcpy(&value, slice(offset, 1, sizeof(T)).data(), sizeof(T));
        return value;
    }

    template<class T> T read() {
        const auto value = at<T>(pos_);
        pos_ += sizeof(T);
        return value;
    }

    template<class T> std::vector<T> array_at(std::uint64_t offset, std::uint64_t count) const {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto part = slice(offset, count, sizeof(T));
        std::vector<T> values(static_cast<std::size_t>(count));
        if (count) std::memcpy(values.data(), part.data(), part.size());
        return values;
    }

    template<class T> std::vector<T> array(std::size_t count) {
        auto values = array_at<T>(pos_, count);
        pos_ += count * sizeof(T);
        return values;
    }

    std::string cstr_at(std::uint64_t offset, std::size_t width) const {
        const auto part = slice(offset, width, 1);
        std::size_t n = 0;
        while (n < width && part[n]) ++n;
        return n ? std::string(reinterpret_cast<const char*>(part.data()), n) : std::string{};
    }

    std::string read_cstr(std::size_t width) {
        auto text = cstr_at(pos_, width);
        pos_ += width;
        return text;
    }

private:
    Bytes slice(std::uint64_t offset, std::uint64_t count, std::size_t width) const {
        if (!width || offset > bytes_.size() || count > (bytes_.size() - offset) / width)
            throw std::runtime_error(truncated_);
        return bytes_.subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(count) * width);
    }

    Bytes bytes_;
    const char* truncated_;
    std::size_t pos_ = 0;
};

} // namespace forzero
