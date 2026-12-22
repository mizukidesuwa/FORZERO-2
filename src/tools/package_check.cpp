#include "race/package_reader.hpp"

#include <chrono>
#include <fstream>
#include <iostream>

namespace {
using namespace forzero;

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error(message);
}

struct TempStory {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("package-check-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    ~TempStory() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    void run(const std::string& source, bool expected, const std::string& label) const {
        std::ofstream output(path, std::ios::binary);
        output << source;
        output.close();
        check(bool(output), "cannot write test story");
        try {
            read_story(path);
        } catch (const std::runtime_error& err) {
            if (!expected) return;
            throw std::runtime_error(label + " rejected " + err.what());
        }
        check(expected, label + " incorrectly accepted");
    }
};
} // namespace

int main() try {
    TempStory test;
    const auto example = read_story("tools/story/example.json");
    check(example.at("chapters").as_array().size() == 2, "chapter count");
    const auto cases = parse_json_file("tools/story/cases.json");
    std::ifstream input("tools/story/example.json", std::ios::binary);
    const std::string original(std::istreambuf_iterator<char>(input), {});
    for (const auto& row : cases.as_array()) {
        const auto& mutation = row.as_array();
        const auto& before = mutation.at(0).as_string();
        const auto& after = mutation.at(1).as_string();
        std::string text = original;
        text.replace(text.find(before), before.size(), after);
        test.run(text, mutation.at(2).as_bool(), before + " -> " + after);
    }
    const std::string legacy = R"({"schemaVersion":1,"id":"legacy","version":"1","chapters":[{"id":"c","entry":"x","nodes":[{"id":"x","type":"dialogue","text":"hello","next":"y"},{"id":"y","type":"end"}]}]})";
    test.run(legacy, true, "legacy dialogue");
    test.run(legacy + std::string(128000 - legacy.size(),' '), true, "byte limit");
    test.run(legacy + std::string(128001 - legacy.size(),' '), false, "oversize");
    test.run("{", false, "bad json");
    auto text = [&](std::string message, bool ok) {
        test.run(std::string(legacy).replace(legacy.find("hello"), 5, message), ok, "dialogue text");
    };
    text("　　", false);
    text("embedded\nnewline", false);
    text("embedded\\nnewline", true);
    std::string emoji;
    for (int i=0; i<600; ++i) emoji += "🚲";
    text(emoji, true);
    text(emoji + "中", false);
    std::cout << "Story v1, v2, " << cases.as_array().size()
              << " original validator comparisons, file length and UTF-16 limits passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
