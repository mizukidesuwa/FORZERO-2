#include "platform/document_transfer.hpp"
#include "world/scenery.hpp"
#include "core/path_utf8.hpp"
#include "race/profile_archive.hpp"
#include "world/map_limits.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#elif defined(SDL_PLATFORM_IOS)
extern "C" void FZChooseDocument(void*, SDL_DialogFileCallback, void*, bool, bool);
extern "C" bool FZShareChallenge(void*, const char*, size_t, const char*);
#endif

namespace forzero {
namespace {
namespace fs=std::filesystem;
using Type=DocumentTransfer::Type;
using std::string;
struct Format {
    SDL_DialogFileFilter filter;
    const char* name;
    std::uint64_t bytes;
};
constexpr std::uint64_t MiB=1024*1024;
constexpr Format formats[]={
    {{"FORZERO ZIP","zip"},"backup",ProfileArchive::max_bytes},
    {{"FORZERO Story","json"},"story",128000},
    {{"FORZERO Scene","fzscene"},"scene",Scenery::file_limit},
    {{"glTF Binary","glb"},"model",max_model_bytes},
    {{"FORZERO Skin","json"},"skin",131072},
    {{"WAVE","wav"},"sound",16*MiB},
    {{"FORZERO Ride","jsonl"},"ride",16*MiB},
    {{"PNG","png"},"views",16*MiB},
    {{"Text","txt"},"prompt",4*MiB},
    {{"FORZERO Map","json"},"map",map_limits::source_bytes+3}, // optional UTF-8 BOM
    // The exported HTML embeds the draft with '<' escaped as a JSON Unicode escape.
    {{"FORZERO Map Editor","html"},"map-editor",4*MiB+6*map_limits::source_bytes},
    {{"FORZERO Challenge","json"},"BudgetChallenge",MiB},
    {{"FORZERO Result","json"},"ChallengeResult",MiB},
    {{"MP3","mp3"},"music",64*MiB},
    {{"FORZERO Sound Pack","zip"},"sounds",65*MiB},
    {{"FORZERO Legacy Ride","json"},"legacy-ride",10000000},
    {{"FORZERO Performance","csv"},"performance",2*MiB}
};
void require(bool ok,const char* why) {
    if(!ok) throw std::runtime_error(why);
}

void copy_document(const string& from,const string& to,std::uint64_t limit) {
    using Stream=std::unique_ptr<SDL_IOStream,decltype(&SDL_CloseIO)>;
    Stream in(SDL_IOFromFile(from.c_str(),"rb"),SDL_CloseIO);
    require(bool(in),"无法读取选择的文件");
    Stream out(SDL_IOFromFile(to.c_str(),"wb"),SDL_CloseIO);
    require(bool(out),"无法写入，请选择可写位置");
    std::array<char,32768> bytes;
    std::uint64_t total=0;
    while(true) {
        const auto n=SDL_ReadIO(in.get(),bytes.data(),bytes.size());
        if(!n) {
            require(SDL_GetIOStatus(in.get())==SDL_IO_STATUS_EOF && total,"文件为空或读取中断");
            break;
        }
        total+=n;
        require(total<=limit,"选择的文件过大");
        require(SDL_WriteIO(out.get(),bytes.data(),n)==n,"写入中断，请检查存储空间");
    }
    require(SDL_CloseIO(out.release()),"无法完成写入");
}

string stamp() {
    return std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
}
} // namespace

struct DocumentTransfer::Request {
    fs::path temporary,local;
    Type type;
    string name,target,notice,error;
    bool saving=false,created=false;
    std::atomic_bool selected=false;
    Operation job;

    static void SDLCALL choose(void* user,const char* const* list,int) {
        using Handle=std::weak_ptr<Request>;
        std::unique_ptr<Handle> handle(static_cast<Handle*>(user));
        if(auto self=handle->lock()) {
            if(!list) self->error="无法打开系统文件选择器";
            else if(*list) self->target=*list;
            self->selected=true;
        }
    }
    void run() {
        fs::create_directories(temporary.parent_path());
        created=fs::create_directory(temporary);
        require(created,"无法创建导入目录");
        const auto& fmt=formats[int(type)];
        if(!saving) copy_document(target,path_utf8(local),fmt.bytes);
        if(job) job(local);
        if(!saving) return;
        require(fs::is_regular_file(local) && fs::file_size(local)>0 && fs::file_size(local)<=fmt.bytes,
                "无法导出文件");
#ifdef SDL_PLATFORM_ANDROID
        if(target.starts_with("content://")) {
            copy_document(path_utf8(local),target,fmt.bytes);
            return;
        }
#endif
        auto final=path_from_utf8(target);
        if(final.extension().empty()) final+=local.extension();
        auto extension=path_utf8(final.extension());
        require(SDL_strcasecmp(extension.c_str(),path_utf8(local.extension()).c_str())==0,"请保留导出的文件扩展名");
        std::error_code ec;
        require(fs::copy_file(local,final,fs::copy_options::none,ec),"请另选新文件，已有文件会保留");
    }
    ~Request() {
        if(created) {
            std::error_code ec;
            fs::remove(local,ec);
            fs::remove(temporary,ec);
        }
    }
};

DocumentTransfer::DocumentTransfer(SDL_Window* window,fs::path dir,fs::path tests)
    :window_(window),scratch_(fs::absolute(dir)),test_files_(std::move(tests)) {}
DocumentTransfer::~DocumentTransfer(){finish();}
void DocumentTransfer::finish() {
    if(worker_.valid()) worker_.wait();
    request_.reset();
    apply_={};
}

string DocumentTransfer::selected_stem() const {
    if(!request_ || !request_->selected || request_->target.starts_with("content://")) return {};
    return path_utf8(path_from_utf8(request_->target).stem());
}
string DocumentTransfer::input_name(Type type) {
    const auto& fmt=formats[int(type)];
    return "FORZERO-"+string(fmt.name)+"."+fmt.filter.pattern;
}
void DocumentTransfer::save(Type type,Operation write,string notice) {
    start(type,true,std::move(write),{},std::move(notice));
}
void DocumentTransfer::open(Type type,Operation read,Operation apply,string notice) {
    start(type,false,std::move(read),std::move(apply),std::move(notice));
}
bool DocumentTransfer::share_challenge(const string& json,bool result) {
    if(busy() || json.empty() || json.size()>MiB || !test_files_.empty()) return false;
#ifdef SDL_PLATFORM_ANDROID
    auto* env=static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    if(!env || env->PushLocalFrame(4)<0) return false;
    auto activity=static_cast<jobject>(SDL_GetAndroidActivity());
    auto type=activity?env->GetObjectClass(activity):nullptr;
    auto method=type?env->GetMethodID(type,"shareChallenge","([BZ)Z"):nullptr;
    auto bytes=method?env->NewByteArray(jsize(json.size())):nullptr;
    if(bytes) env->SetByteArrayRegion(bytes,0,jsize(json.size()),reinterpret_cast<const jbyte*>(json.data()));
    bool ok=bytes && !env->ExceptionCheck() && env->CallBooleanMethod(activity,method,bytes,jboolean(result));
    if(env->ExceptionCheck()) {env->ExceptionClear();ok=false;}
    env->PopLocalFrame(nullptr);
    return ok;
#elif defined(SDL_PLATFORM_IOS)
    auto window=SDL_GetPointerProperty(SDL_GetWindowProperties(window_),SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER,nullptr);
    return FZShareChallenge(window,json.data(),json.size(),input_name(result?Type::Result:Type::Challenge).c_str());
#else
    (void)result;
    return false;
#endif
}
void DocumentTransfer::start(Type type,bool save,Operation job,Operation apply,string notice) {
    if(busy()) return;
    request_=std::make_shared<Request>();
    auto& req=*request_;
    req.type=type;req.saving=save;req.job=std::move(job);req.notice=std::move(notice);
    apply_=std::move(apply);
    const auto& fmt=formats[int(type)];
    auto id=stamp();
    req.temporary=scratch_/id;
    req.local=req.temporary/input_name(type);
    req.name="FORZERO-"+string(fmt.name)+"-"+id+"."+fmt.filter.pattern;
    if(!test_files_.empty()) {
        req.target=path_utf8(fs::absolute(test_files_/input_name(type)));
        req.selected=true;
        return;
    }
#ifdef SDL_PLATFORM_IOS
    if(!save && (type==Type::Challenge || type==Type::Music || type==Type::Playback || type==Type::LegacyRide)) {
        auto window=SDL_GetPointerProperty(SDL_GetWindowProperties(window_),SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER,nullptr);
        FZChooseDocument(window,Request::choose,new std::weak_ptr<Request>(request_),type==Type::Music,type==Type::Playback);
        return;
    }
    if(const char* dir=SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS)) {
        const auto file=fs::path(dir)/(save?req.name:input_name(type));
        req.target=path_utf8(file);
        std::error_code ec;
        if(!save && !fs::is_regular_file(fs::symlink_status(file,ec)))
            req.error="请在“文件”中放入 "+input_name(type);
        if(save) req.notice="已导出到“文件”中的 FORZERO 2";
    } else req.error="无法打开文稿目录";
    req.selected=true;
#else
    auto* handle=new std::weak_ptr<Request>(request_);
    const auto* filter=&fmt.filter;
#ifdef SDL_PLATFORM_ANDROID
    // Unknown extensions such as .fzscene need the system's all-files picker.
    if(type==Type::Model || type==Type::Scene || type==Type::Playback) filter=nullptr;
    if(save) SDL_SetHint("FORZERO_EXPORT_NAME",req.name.c_str());
#endif
    if(save) SDL_ShowSaveFileDialog(Request::choose,handle,window_,filter,filter?1:0,req.name.c_str());
    else SDL_ShowOpenFileDialog(Request::choose,handle,window_,filter,filter?1:0,nullptr,false);
#endif
}
std::optional<string> DocumentTransfer::poll() {
    if(!request_ || !request_->selected) return {};
    auto req=request_;
    try {
        if(!req->error.empty()) req->notice=req->error;
        else if(req->target.empty()) req->notice="已取消";
        else {
            if(!worker_.valid()) {
                worker_=std::async(std::launch::async,[job=req.get()]{job->run();});
                return {};
            }
            if(worker_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return {};
            worker_.get();
            if(apply_) apply_(req->local);
        }
    } catch(const std::exception& e) {
        SDL_Log("File transfer: %s",e.what());
        if(req->type==Type::Story) req->notice=string("剧情导入失败  ")+e.what();
        else if(req->type==Type::Map && !req->saving) req->notice=string("地图导入失败  ")+e.what();
        else if(req->type==Type::Music) req->notice="请检查 MP3 是否可播放，限 64 MiB、1 小时";
        else if(req->type==Type::SoundPack) req->notice=string("音效包操作失败  ")+e.what();
        else req->notice=req->saving?"导出失败，请选择新文件并检查存储空间":"导入失败，请检查文件类型和内容";
    }
    request_.reset();
    apply_={};
    return req->notice;
}
} // namespace forzero
