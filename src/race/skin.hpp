#pragma once

#include "race/journey_page.hpp"

#include <chrono>
#include <filesystem>
#include <memory>
#include <string_view>

namespace forzero {

struct SkinGeometry;
struct RiderSkin {
    std::string id, label, hash, json;
    int version = 0, triangles = 0, dynamic_triangles = 0;
    bool bike = false, trail = false;
    std::shared_ptr<const SkinGeometry> geometry;
};
using SkinPtr = std::shared_ptr<const RiderSkin>;

// Accept a model spec, proposal or fenced JSON. Throws with a field diagnostic.
SkinPtr parse_skin(std::string_view text);

class SkinStudio {
public:
    void load(const std::filesystem::path& save_dir);
    void inspect(std::string_view json);
    void import_file(const std::filesystem::path& path);
    void rename(std::string_view label);
    JourneyPage page() const;
    void select(std::string_view id);
    SkinPtr preview() const { return original_ ? pinned_ : trying_ ? candidate_ : active_; }
    static SkinPtr example();
    const RiderSkin* display() const;
    SkinPtr active() const { return active_; }
    const auto& collection() const { return library_; }
    bool readable() const { return !dir_.empty(); }
    bool frozen() const { return frozen_; }
    int angle() const { return angle_; }
    std::filesystem::path sheet_path(bool trail) const;
    void sheet_result(bool ok);
    const std::filesystem::path& latest_export() const {return latest_export_;}
    bool expire_confirmation() {
        if(confirm_==std::chrono::steady_clock::time_point{} || std::chrono::steady_clock::now()<confirm_) return false;
        confirm_={};
        message_="已取消删除";
        return true;
    }
    void cancel() {
        trying_ = original_ = locking_ = false;
        candidate_.reset(); pinned_.reset(); locked_.clear();
        confirm_ = {}; message_.clear();
        frozen_=false; angle_=-1;
    }

private:
    std::filesystem::path dir_,latest_export_;
    std::vector<SkinPtr> library_;
    SkinPtr active_, candidate_, pinned_;
    std::vector<std::string> locked_;
    bool trying_ = false, original_ = false, locking_ = false;
    bool frozen_=false;
    int angle_=-1;
    std::chrono::steady_clock::time_point confirm_{};
    std::string message_;
    void save(SkinPtr skin, bool remove = false);
};

} // namespace forzero
