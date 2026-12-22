#pragma once
#include "world/scenery.hpp"
namespace forzero::scenery {
struct Prop {
    ExternalModel model;
    std::vector<SceneObstacle> blocks;
};
const Prop& built_in(const std::string& name);
} // namespace forzero::scenery
