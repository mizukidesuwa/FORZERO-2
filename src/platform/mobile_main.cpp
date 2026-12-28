// Keep SDL_main's preprocessor alias local. PlaybackRecord also has a member named main.
#include <iostream>
#include <cstdlib>
#include <fstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

int run_client(int argc, char** argv);

namespace {
// Android drops native stdout by default. Only enabled for an explicit test
// launch, so ordinary player sessions do not log rides, settings or paths.
class CheckOutput final : public std::streambuf {
    std::string line_;
    std::streambuf* prior_=nullptr;
#ifdef SDL_PLATFORM_IOS
    std::ofstream trace_;
#endif
    int_type overflow(int_type c) override {
        if(traits_type::eq_int_type(c,traits_type::eof())) return traits_type::not_eof(c);
        if(c=='\n') sync();
        else line_+=traits_type::to_char_type(c);
        return c;
    }
    int sync() override {
        if(!line_.empty()) {
            SDL_Log("%s",line_.c_str());
#ifdef SDL_PLATFORM_IOS
            if(trace_.is_open()) trace_<<line_<<std::endl;
#endif
        }
        line_.clear();
        return 0;
    }
public:
    CheckOutput(int argc,char** argv) {
        for(int i=1;i<argc;++i) {
            const std::string_view arg=argv[i];
            if(arg.starts_with("--verify-") || arg.starts_with("--endurance-seconds=") ||
               arg=="--isolate-script-input") {
#ifdef SDL_PLATFORM_IOS
                if(auto* trace=std::getenv("FORZERO_TEST_LOG")) trace_.open(trace);
#endif
                prior_=std::cout.rdbuf(this);
                break;
            }
        }
    }
    void complete(int result) {
        if(prior_) sync();
#ifdef SDL_PLATFORM_IOS
        if(trace_.is_open()) trace_<<"FORZERO client completed result="<<result<<std::endl;
#endif
        SDL_Log("FORZERO client completed result=%d",result);
    }
    ~CheckOutput() override {
        if(prior_) {sync();std::cout.rdbuf(prior_);}
    }
};
}

int main(int argc, char** argv) {
    CheckOutput output(argc,argv);
    const auto result=run_client(argc,argv);
    if(argc>1) output.complete(result);
    return result;
}
