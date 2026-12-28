#include "core/atomic_file.hpp"
#include "core/json.hpp"
#include "core/path_utf8.hpp"

#include <chrono>
#include <iostream>
#include <iterator>
#include <stdexcept>

using namespace forzero;
namespace fs = std::filesystem;

namespace {
void check(bool ok, const char* why) {
    if (!ok) throw std::runtime_error(why);
}

std::string bytes(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    check(in.good(), "read fixture");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void check_json() {
    // RFC 8259 strict JSON number rejection
    for (const char* bad : {"-inf", "-nan", "-01", "1.", "01"}) {
        bool threw = false;
        try { (void)parse_json(bad); } catch (const std::exception&) { threw = true; }
        if (!threw) throw std::runtime_error(std::string("JSON parser failed to reject invalid number: ") + bad);
    }
    std::string value = "\"\\";
    for (int i = 0; i < 32; ++i) value += char(i);
    const auto escaped = json_escape(value);
    for (unsigned char c : escaped) check(c >= 32, "unescaped control character");
    const auto quoted = "\"" + escaped + "\"";
    check(to_json_string(JsonValue::make_string(value)) == quoted, "different JSON string writers");
    check(parse_json(quoted).as_string() == value, "lost JSON control character");
    check(parse_json("{" + quoted + ":1}").at(value).as_int() == 1, "escaped key");
}

void check_files(const fs::path& root) {
    const fs::path child = fs::path(u8"\u9a91\u884c A") / u8"\u8def\u7ebf 1.json";
    check(path_from_utf8(path_utf8(child)) == child, "native UTF-8 path");
    check(generic_path_utf8(child) == path_utf8(child.parent_path()) + "/" + path_utf8(child.filename()),
          "generic UTF-8 separator");
    check(path_from_utf8(generic_path_utf8(child)) == child, "generic UTF-8 path");
    const auto path = root / child;
    check(fs::create_directory(path.parent_path()), "fixture directory");
    auto tmp = path;
    tmp += ".tmp";
    std::error_code ec;
    {
        AtomicFile initial(path);
        initial.stream() << "old\n";
        check(initial.commit(&ec) && !ec && !fs::exists(tmp), "create");
    }
    {
        AtomicFile canceled(path);
        canceled.stream() << "partial";
        check(bytes(path) == "old\n", "early publication");
    }
    check(!fs::exists(tmp) && bytes(path) == "old\n", "cancel");
    {
        AtomicFile failed(path);
        failed.stream() << "partial";
        failed.stream().setstate(std::ios::badbit);
        check(!failed.commit(), "failed stream was published");
    }
    check(!fs::exists(tmp) && bytes(path) == "old\n", "write failure cleanup");
    check(fs::create_directory(tmp), "block temporary file");
    {
        AtomicFile blocked(path);
        check(!blocked.stream() && !blocked.commit(&ec), "blocked temporary file");
    }
    check(fs::is_directory(tmp) && bytes(path) == "old\n", "removed unowned temporary path");
    fs::remove(tmp);
    fs::create_hard_link(path, tmp, ec);
    if (!ec) {
        AtomicFile linked(path);
        check(!linked.commit() && bytes(path) == "old\n", "temporary alias truncated original");
        fs::remove(tmp);
    }
    {
        AtomicFile replace(path, std::ios::out);
        replace.stream() << "new\n";
        check(replace.commit(), "replace");
    }
#ifdef _WIN32
    check(bytes(path) == "new\r\n", "Windows text mode");
#else
    check(bytes(path) == "new\n", "text mode");
#endif
    const auto folder = root / "folder";
    check(fs::create_directory(folder), "block rename");
    {
        AtomicFile blocked(folder);
        blocked.stream() << "not a directory";
        check(!blocked.commit(&ec) && ec, "rename unexpectedly succeeded");
    }
    check(fs::is_directory(folder) && !fs::exists(root / "folder.tmp"), "rename failure cleanup");
    fs::remove(folder);
    fs::remove(path);
    fs::remove(path.parent_path());
}
} // namespace

int main() try {
    check_json();
    const auto root = fs::temp_directory_path() /
        ("fz-atomic-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root), "temporary directory collision");
    std::cout << "Atomic file fixture " << path_utf8(root) << '\n';
    check_files(root);
    check(fs::remove(root), "fixture cleanup");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
