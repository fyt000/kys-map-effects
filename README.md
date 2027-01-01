# KYS Map Effects

A C++23 library for rendering isometric KYS maps with numbered artwork, connected terrain, biome materials, lamps, daylight, weather, reflections and battle contacts. Hosts keep their own game state, input, timing, audio, saves and UI. This repository contains no game data, artwork or saves.

## Build

Use SDL3, SDL3_image with PNG and WebP support, and Glaze. For a standalone build with a configured vcpkg installation, run

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The tests use synthetic maps and in-memory images. They cover numeric ID binding, missing records, deferred image loading, ground bounds, wall and event ordering, battlefield depth and SDL output.

## Integrate

Pin a revision in each consumer.

```sh
git submodule add https://github.com/fyt000/kys-map-effects.git kys-map-effects
git submodule update --init --recursive
```

```cmake
find_package(SDL3 CONFIG REQUIRED)
find_package(SDL3_image CONFIG REQUIRED)
find_package(glaze CONFIG REQUIRED)
add_subdirectory(kys-map-effects)
target_link_libraries(game PRIVATE kys::map_effects)
```

With Visual Studio 2026, reference `kys-map-effects.vcxproj` and add `kys-map-effects/include` to the host's include path. The x64 Release project matches KYS-CPP's static CRT. The CMake target uses the parent's runtime. Single-threaded WebAssembly advances the same rendering jobs in slices. Set `KYS_WEB_THREADS=ON` in a pthread-enabled Emscripten build.

### Host responsibilities

1. Open [HdPack](include/kys_hd_pack.h) with the game root including its trailing slash. Loose files work by default. [ArtworkIO](include/kys_artwork_io.h) optionally supplies bytes from ZIP files and scheduling hints for web bundles. All file reads run on the caller's thread.
2. Bind the host's numbered images by bank and integer ID. `numberedTile("world", id)` reads optional `resource/mmap/index.json` metadata from a version 2 pack. Scene and battle use `smap` and `battle`. Missing entries remain missing. A biome kit without a battle table uses scene materials for the whole bank. The host chooses whether to reuse scene artwork when the complete battle bank is absent.
3. Pass the five packed world planes as [WorldMap](include/kys_map_geometry.h). For scene and battle maps call `TerrainCache::configure`, then `buildScene` or `buildBattle` when the layout changes. Update animated event pictures with `updateEvents`. The raw map words hold doubled IDs. Coordinates are row then column. Logical tile size is 36 × 18. The record pivot is zero-based and measured in logical pixels. A standard KYS-CPP offset is one-based and measured in physical pixels.
4. Set `EnvironmentOptions::directory` to the mod's `biomes` directory and call `Environment::open`. Keep the environment, artwork, terrain, and sprite storage alive until [MapScroll](include/kys_world.h) stops. On a settings change reset the scroll cache and call `Environment::setOptions`.
5. Use [SdlMapTarget](include/kys_sdl_map.h) with the host renderer and set its `output` rectangle in destination pixels. Call `drawWorld`, `drawScene` or `drawBattle`, then draw the game's own actors, cursor and UI as needed. A host with a deferred render queue can implement [MapTarget](include/kys_map_target.h) instead. Only the host presents the frame.

For a working example of a renderer-independent test see [map_tests.cpp](tests/map_tests.cpp). The [modding guide](https://github.com/fyt000/kys-dragon/blob/main/docs/artwork/PORTING.md) explains the optional sidecars and image masks.

## Origin

Extracted from [KYS Dragon](https://github.com/fyt000/kys-dragon/tree/e2d77b0f25ed76f99bdcd9c1f66cff76ee9cf9f9) and its SDL integration for KYS-CPP. The [MIT license](LICENSE) covers this library's source. Supply game resources separately under their own terms.
