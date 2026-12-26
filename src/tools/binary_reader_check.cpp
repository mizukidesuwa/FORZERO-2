#include "core/binary_reader.hpp"
#include <iostream>
#include <string_view>

int main() try {
    const auto require = [](bool condition, const char* reason) {
        if (!condition) throw std::runtime_error(reason);
    };
    const std::uint8_t bytes[] = {
        0xff, 0x78, 0x56, 0x34, 0x12, 0, 0, 0x80, 0x3f,
        'a', 0, 'x', 'b', 'c', 1, 0, 2, 0,
        3, 0, 4, 0  // Adjacent section outside the reader's view.
    };
    const auto section = std::span(bytes).first(18);
    forzero::BinaryReader r(section, "test range");
    r.skip(1);
    require(r.read<std::uint32_t>() == 0x12345678, "unaligned little-endian integer");
    require(r.at<std::uint64_t>(1) == 0x3f80000012345678ull, "absolute offset");
    require(r.cstr_at(9, 3) == "a", "fixed string terminator");
    require(r.read<float>() == 1.f, "random access moved cursor");
    require(r.read_cstr(3) == "a" && r.read_cstr(2) == "bc", "fixed string width");
    const std::vector<std::uint16_t> expected{1, 2};
    require(r.array_at<std::uint16_t>(14, 2) == expected, "absolute array");
    const auto reject = [&](auto read) {
        const auto before = r.remaining();
        try { read(); }
        catch (const std::runtime_error& error) {
            require(std::string_view(error.what()) == "test range", "diagnostic lost");
            require(r.remaining() == before, "failed read advanced cursor");
            return;
        }
        throw std::runtime_error("invalid range accepted");
    };
    reject([&] { r.at<std::uint32_t>(UINT64_MAX); });
    reject([&] { r.array_at<float>(1, UINT64_MAX / 4 + 1); });
    reject([&] { r.array<std::uint16_t>(3); });
    reject([&] { r.read_cstr(5); });
    reject([&] { r.read<double>(); });
    reject([&] { r.take(SIZE_MAX / 2 + 1, 2); });
    reject([&] { r.take(1, 0); });
    require(r.array<std::uint16_t>(2) == expected && !r.remaining(), "array at end");
    require(r.take(0).empty() && r.array<int>(0).empty(), "empty section");
    reject([&] { r.skip(1); });
    r = forzero::BinaryReader(section);
    const auto view = r.take(3, 2);
    require(view.data() == bytes && view.size() == 6 && r.remaining() == 12, "borrowed view");
    std::cout << "binary offsets, cursor, arrays, strings and truncated ranges passed\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
