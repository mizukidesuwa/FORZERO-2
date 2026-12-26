#pragma once
#include <filesystem>
#include <fstream>

namespace forzero {

// One writer per destination. The caller owns directory creation, overwrite
// policy and serialization. Keep the .tmp suffix short for long record paths.
// A successful rename publishes a closed file, without a durability guarantee.
class AtomicFile {
public:
    explicit AtomicFile(const std::filesystem::path& path,
                        std::ios::openmode mode = std::ios::binary)
        : target_(path), pending_{path} {
        pending_.path += ".tmp";
        // A stale regular scratch file can be reused, but following a link
        // could truncate the destination before a successful commit.
        std::error_code ec;
        const auto status = std::filesystem::symlink_status(pending_.path, ec);
        if (status.type() != std::filesystem::file_type::not_found &&
            (!std::filesystem::is_regular_file(status) ||
             std::filesystem::hard_link_count(pending_.path, ec) != 1)) {
            out_.setstate(std::ios::failbit);
            return;
        }
        out_.open(pending_.path, mode | std::ios::trunc);
        pending_.owned = out_.is_open();
    }

    AtomicFile(const AtomicFile&) = delete;
    AtomicFile& operator=(const AtomicFile&) = delete;
    std::ostream& stream() { return out_; }

    // Open/write/close failures return false. Rename errors throw unless the
    // caller requests an error code, like std::filesystem::rename.
    [[nodiscard]] bool commit(std::error_code* rename_error = nullptr) {
        if (rename_error) rename_error->clear();
        out_.close();
        if (!out_) return false;
        if (rename_error) {
            std::filesystem::rename(pending_.path, target_, *rename_error);
            if (*rename_error) return false;
        } else {
            std::filesystem::rename(pending_.path, target_);
        }
        pending_.owned = false;
        return true;
    }

private:
    std::filesystem::path target_;
    struct Pending {
        std::filesystem::path path;
        bool owned = false;
        ~Pending() {
            if (!owned) return;
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    } pending_;
    std::ofstream out_; // Closed before Pending cleans up on cancellation or exceptions.
};

} // namespace forzero
