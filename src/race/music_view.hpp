#pragma once
#include <string>

namespace forzero {

// A snapshot, with no decoder or file access in the HUD.
struct MusicView {
    std::string title, artist, status;
    double position=0, length=0;
    int volume=0, theme=0;
    bool playing=false, automatic=false, liked=false, mini=false;
};

} // namespace forzero
