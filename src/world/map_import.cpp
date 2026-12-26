#include "world/map_import.hpp"
#include "world/map_limits.hpp"
#include <quickjs.h>
#include <miniz.h>
#include <chrono>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace forzero {
namespace {
#include "world/map_import_data.inc"
using namespace std::chrono;
using std::string;
template<size_t N> string unpack(const unsigned char (&data)[N],mz_ulong length) {
    string out(length,'\0');
    if(mz_uncompress(reinterpret_cast<unsigned char*>(out.data()),&length,data,N)!=MZ_OK || length!=out.size())
        throw std::runtime_error("地图工具解压失败");
    return out;
}

struct Value {
    JSContext* c;
    JSValue v;
    Value(JSContext* ctx,JSValue value):c(ctx),v(value) {
        if(JS_IsException(v)) {
            JSValue ex=JS_GetException(c);
            const char* text=JS_ToCString(c,ex);
            string message=text?text:"地图过于复杂";
            JS_FreeCString(c,text);
            JS_FreeValue(c,ex);
            throw std::runtime_error(message);
        }
    }
    Value(const Value&)=delete;
    ~Value(){ JS_FreeValue(c,v); }
    Value get(const char* field) const {return {c,JS_GetPropertyStr(c,v,field)};}
    string str() const {
        size_t n=0;
        auto bytes=JS_ToCStringLen(c,&n,v);
        if(!bytes) throw std::runtime_error("无法读取地图文本");
        string result(bytes,n);
        JS_FreeCString(c,bytes);
        return result;
    }
    void save(const std::filesystem::path& path) const {
        size_t n=0;
        auto bytes=JS_GetArrayBuffer(c,&n,v);
        if(!bytes || !n) throw std::runtime_error("地图转换失败");
        std::ofstream file(path,std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes),n);
        file.close();
        if(!file) throw std::runtime_error("无法写入地图库，请检查存储空间");
    }
};

JSValue utf8(JSContext* ctx,JSValueConst,int argc,JSValueConst* args) {
    if(!argc) return JS_EXCEPTION;
    size_t n=0;
    auto text=JS_ToCStringLen(ctx,&n,args[0]);
    if(!text) return JS_EXCEPTION;
    auto bytes=JS_NewArrayBufferCopy(ctx,reinterpret_cast<const uint8_t*>(text),n);
    JS_FreeCString(ctx,text);
    return bytes;
}
} // namespace

ImportedMap compile_map(const string& source,const std::filesystem::path& folder,MapOutput output,std::string_view expected_hash) {
    if(source.size()>map_limits::source_bytes) throw std::runtime_error("地图超过 "+std::to_string(map_limits::source_bytes)+" 字节");
    // A fresh interpreter per job, without OS bindings or a module loader.
    // The only evaluated source is the immutable bundled converter.
    std::unique_ptr<JSRuntime,decltype(&JS_FreeRuntime)> runtime(JS_NewRuntime(),JS_FreeRuntime);
    if(!runtime) throw std::bad_alloc();
    auto rt=runtime.get();
    JS_SetMemoryLimit(rt,384u<<20);
    JS_SetMaxStackSize(rt,384u<<10);
    auto end=steady_clock::now()+seconds(45);
    JS_SetInterruptHandler(rt,[](JSContext*,void* p)->int {
        return steady_clock::now()>*static_cast<steady_clock::time_point*>(p);
    },&end);
    std::unique_ptr<JSContext,decltype(&JS_FreeContext)> context(JS_NewContext(rt),JS_FreeContext);
    auto c=context.get();
    if(!c) throw std::bad_alloc();
    Value global(c,JS_GetGlobalObject(c));
    JS_SetPropertyStr(c,global.v,"utf8",JS_NewCFunction(c,utf8,"utf8",1));
    const auto code=unpack(compiler,compiler_size);
    Value script(c,JS_Eval(c,code.c_str(),code.size(),"map-import",JS_EVAL_TYPE_GLOBAL));
    auto fn=global.get("convertMap");
    string mounts,geometry;
    if(output!=MapOutput::World) {mounts=unpack(rig,rig_size);geometry=unpack(bike,bike_size);}
    Value input(c,JS_NewStringLen(c,source.data(),source.size()));
    if(input.str()!=source) throw std::runtime_error("请使用 UTF-8 地图文件");
    Value info(c,JS_NewStringLen(c,mounts.data(),mounts.size()));
    Value model(c,JS_NewArrayBufferCopy(c,reinterpret_cast<const uint8_t*>(geometry.data()),geometry.size()));
    JSValue args[]{input.v,info.v,model.v};
    Value result(c,JS_Call(c,fn.v,global.v,3,args));
    auto hash=result.get("hash").str();
    if (!expected_hash.empty() && expected_hash!=hash)
        throw std::runtime_error("地图内容已更改，无法复用旧网格");
    if(output!=MapOutput::Mesh) result.get("world").save(folder/"world.fzwq");
    if(output!=MapOutput::World) {
        result.get("mesh").save(folder/"building");
        std::filesystem::rename(folder/"building",folder/"scene.fzmesh");
    }
    if(output==MapOutput::Mesh) return {};
    auto details=result.get("details").str();
    if (details.size()>16*1024*1024) throw std::runtime_error("地图转换数据过大");
    return {result.get("canonical").str(),std::move(hash),parse_json(details)};
}

string map_editor_html(const string& draft) {
    auto html=unpack(editor,editor_size);
    if(!draft.empty()) {
        // The editor reads a JSON data block. Even a literal closing script
        // tag in a map label must remain inert when opened from disk.
        string quoted;
        for(char c:draft) if(c=='<') quoted+="\\u003c"; else quoted+=c;
        html.insert(html.find("<script>"),"<script type=\"application/json\" id=\"local-map\">"+quoted+"</script>");
    }
    return html;
}
}
