#pragma once

namespace forzero::audio {
// Called before opening SDL output and when focus returns. Never changes
// system volume, requests exclusive focus, or reads another app's samples.
bool outside_audio(bool opening,bool previous=false);
}
