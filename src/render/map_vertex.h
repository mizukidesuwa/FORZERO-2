// Shared by the native baker, reader and both map vertex shaders.
// One uint32 addresses up to 20K UVs and 209K three-vec2 surface records.
// Larger inputs use direct float vertices. Neither table quantizes floats.
#define FZ_MAP_UVS 20480u
