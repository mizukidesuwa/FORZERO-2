# cgltf v1.15

- **Upstream repository**: https://github.com/jkuhlmann/cgltf
- **Version**: v1.15
- **Commit**: `360db1a95480fe102ae9c69b27c5d101167ff5ba`
- **Official archive URL**: https://codeload.github.com/jkuhlmann/cgltf/tar.gz/360db1a95480fe102ae9c69b27c5d101167ff5ba
- **Archive**: `cgltf-v1.15.tar.gz`
- **Archive SHA-256**: `445d135cf793232ae6a585ca1404e4ff28d4f4dbca070689034fe780370ac84a`
- **Extracted files**:
  - `cgltf.h` — SHA-256 `e378a21c084bf1f288bb799de827bb26906efb024255f1ecf1705ea13f11c6ec` (unmodified upstream)
  - `LICENSE` — SHA-256 `f619925f80ef862497aaf8e8155ef218fa6a2190055129523ca3df9119a9ba95` (unmodified upstream, MIT License)
- **Integration**: Privately included in `src/render/gltf_loader.cpp` with `#define CGLTF_IMPLEMENTATION` (no global include path or duplicate implementation macro). External file and URI reads are disabled at the adapter boundary; only FORZERO's bounded single-embedded-BIN GLB subset is accepted.
