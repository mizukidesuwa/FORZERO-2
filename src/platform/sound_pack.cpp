#include "platform/audio_engine.hpp"
#include <miniz.h>
#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace forzero {
namespace {
namespace fs=std::filesystem;
constexpr std::uint64_t MiB=1024*1024;
void check(bool ok,const char* message) {
    if(!ok) throw std::runtime_error(message);
}
using File=std::unique_ptr<std::FILE,decltype(&std::fclose)>;
File open_pack_file(const fs::path& path,bool create=false) {
#ifdef _WIN32
    return {::_wfopen(path.c_str(),create?L"wbx":L"rb"),std::fclose};
#else
    return {std::fopen(path.c_str(),create?"wbx":"rb"),std::fclose};
#endif
}
struct Zip {
    mz_zip_archive state{};
    ~Zip(){if(state.m_pState) mz_zip_end(&state);}
};
struct Pending {
    fs::path temp,target,previous;
    bool published=false;
    ~Pending(){
        std::error_code ec;
        if(!temp.empty() && !published) fs::remove(temp,ec);
    }
};
void budget(std::uint64_t& total,std::uint64_t n) {
    check(n && n<=16*MiB && n<=64*MiB-total,"每项限 16 MiB，整包解压后限 64 MiB");
    total+=n;
}
}

AudioEngine::PackSlots AudioEngine::install_pack(const fs::path& source,const fs::path& folder,int selected) {
    check(selected>=-1 && selected<SoundCount && !folder.empty(),"请选择音效和应用范围");
    check(fs::is_regular_file(fs::symlink_status(source)) && fs::file_size(source)<=65*MiB,"音效包不可读或过大");
    auto input=open_pack_file(source);
    Zip zip;
    auto* z=&zip.state;
    check(input && mz_zip_reader_init_cfile(z,input.get(),0,0),"无法读取 ZIP");
    const auto count=mz_zip_reader_get_num_files(z);
    check(count && count<=SoundCount,"ZIP 根目录请放 1 至 12 项 WAV");
    fs::create_directories(folder);
    check(fs::is_directory(fs::symlink_status(folder)),"音效目录不可用");
    PackSlots seen{},applied{};
    std::array<Pending,SoundCount> changes;
    std::uint64_t total=0;
    const auto stamp=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    for(mz_uint i=0;i<count;++i) {
        mz_zip_archive_file_stat stat{};
        check(mz_zip_reader_file_stat(z,i,&stat) && stat.m_is_supported && !stat.m_is_encrypted &&
              !stat.m_is_directory,"音效包不支持目录、加密或此压缩方式");
        const std::string_view name(stat.m_filename);
        int slot=SoundCount;
        for(int s=0;s<SoundCount;++s) if(name==sound_slots[s].file) slot=s;
        if(name=="checkpoint.wav") slot=Gate;
        check(slot<SoundCount && mz_zip_reader_get_filename(z,i,nullptr,0)==name.size()+1 && !seen[slot],
              "请按音效槽位命名，检查重复项或多余文件");
        seen[slot]=true;
        budget(total,stat.m_uncomp_size);
        if(selected!=-1 && slot!=selected) continue;
        // All output paths come from the local slot table. Stage beside the
        // destination so publishing a clip never crosses filesystem boundaries.
        auto& item=changes[slot];
        item.target=wav_target(folder,slot);
        const auto temp=folder/(".pack-"+stamp+"-"+sound_slots[slot].file+".tmp");
        auto output=open_pack_file(temp,true);
        check(bool(output),"无法创建音效缓存");
        item.temp=temp;
        check(mz_zip_reader_extract_to_cfile(z,i,output.get(),0) && std::fclose(output.release())==0,
              "音效解压失败，请检查文件和存储空间");
        SoundClip clip;
        check(load_wav_file(temp,clip),"包内含无效 WAV 或时长超过 30 秒");
        applied[slot]=true;
    }
    check(selected==-1 || applied[selected],"音效包里没有当前选项");
    // Validate and preserve every original before publishing any replacement.
    for(auto& item:changes) if(!item.temp.empty() && fs::exists(fs::symlink_status(item.target))) {
        item.previous=keep_previous(item.target);
        fs::copy_file(item.target,item.previous);
    }
    try {
        for(auto& item:changes) if(!item.temp.empty()) {
            fs::rename(item.temp,item.target);
            item.published=true;
        }
    } catch(...) {
        bool restored=true;
        for(auto& item:changes) if(item.published) {
            std::error_code ec;
            if(item.previous.empty()) fs::remove(item.target,ec);
            else fs::rename(item.previous,item.target,ec);
            if(ec) restored=false;
        }
        check(restored,"部分文件未还原，请检查 removed 目录并重新扫描");
        throw std::runtime_error("无法写入，已撤销本次导入");
    }
    return applied;
}

void AudioEngine::export_pack(const fs::path& folder,const fs::path& destination) {
    check(!folder.empty() && fs::is_directory(fs::symlink_status(folder)),"此范围还没有个人音效");
    auto output=open_pack_file(destination,true);
    Zip zip;
    auto* z=&zip.state;
    check(output && mz_zip_writer_init_cfile(z,output.get(),0),"无法创建音效包");
    std::uint64_t total=0;
    for(int slot=0;slot<SoundCount;++slot) {
        const auto path=wav_target(folder,slot);
        if(!fs::exists(fs::symlink_status(path))) continue;
        SoundClip clip;
        check(load_wav_file(path,clip),"请先检查不可读的个人音效");
        const auto size=fs::file_size(path);
        budget(total,size);
        auto in=open_pack_file(path);
        check(in && mz_zip_writer_add_cfile(z,sound_slots[slot].file,in.get(),size,nullptr,nullptr,0,1,
                                            nullptr,0,nullptr,0),"写入音效包失败");
    }
    check(total>0,"此范围还没有个人音效");
    check(mz_zip_writer_finalize_archive(z) && mz_zip_writer_end(z) && std::fclose(output.release())==0,
          "音效包未完整写入");
}
} // namespace forzero
