#include "core/read_only_file.hpp"
#include <fstream>
#include <limits>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace forzero {

void ReadOnlyFile::Unmap::operator()(const std::uint8_t* view) const noexcept {
#if defined(_WIN32)
    UnmapViewOfFile(view);
#elif defined(__unix__) || defined(__APPLE__)
    munmap(const_cast<std::uint8_t*>(view),size);
#else
    (void)view;
#endif
}

bool ReadOnlyFile::open(const std::filesystem::path& path) {
    mapped_.reset();
    buffer_.clear();
    constexpr auto limit=std::numeric_limits<std::size_t>::max();
#if defined(_WIN32)
    auto file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                          OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file!=INVALID_HANDLE_VALUE) {
        LARGE_INTEGER length{};
        if(GetFileSizeEx(file,&length) && length.QuadPart>0 && std::uint64_t(length.QuadPart)<=limit) {
            if(auto section=CreateFileMappingW(file,nullptr,PAGE_READONLY,0,0,nullptr)) {
                mapped_.get_deleter().size=static_cast<std::size_t>(length.QuadPart);
                mapped_.reset(static_cast<const std::uint8_t*>(MapViewOfFile(section,FILE_MAP_READ,0,0,0)));
                CloseHandle(section);
            }
        }
        CloseHandle(file);
    }
#elif defined(__unix__) || defined(__APPLE__)
    const int fd=::open(path.c_str(),O_RDONLY|O_CLOEXEC);
    if(fd>=0) {
        struct stat info{};
        if(fstat(fd,&info)==0 && S_ISREG(info.st_mode) && info.st_size>0 && std::uint64_t(info.st_size)<=limit) {
            const auto size=static_cast<std::size_t>(info.st_size);
            auto* view=mmap(nullptr,size,PROT_READ,MAP_PRIVATE,fd,0);
            if(view!=MAP_FAILED) {
                mapped_.get_deleter().size=size;
                mapped_.reset(static_cast<const std::uint8_t*>(view));
            }
        }
        close(fd);
    }
#endif
    if(mapped_) return true;

    // Some asset providers do not support mapping.
    return open_buffered(path);
}

bool ReadOnlyFile::open_buffered(const std::filesystem::path& path) {
    mapped_.reset();
    buffer_.clear();
    constexpr auto limit=std::numeric_limits<std::size_t>::max();
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input) return false;
    const std::streamoff length_bytes=input.tellg();
    if(length_bytes<=0 || std::uint64_t(length_bytes)>limit) return false;
    buffer_.resize(static_cast<std::size_t>(length_bytes));
    input.seekg(0);
    if(input.read(reinterpret_cast<char*>(buffer_.data()),length_bytes)) return true;
    buffer_.clear();
    return false;
}
} // namespace forzero
