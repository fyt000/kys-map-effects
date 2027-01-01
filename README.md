# KYS Map Effects

A C++23 library for rendering isometric KYS maps with numbered artwork, connected terrain, biome materials, lamps, daylight, weather, reflections and battle contacts. Hosts keep their own game state, input, timing, audio, saves and UI. This repository contains no game data, artwork or saves.

## Build

Use SDL3, SDL3_image with PNG and WebP support, and Glaze. For a standalone build with a configured vcpkg installation, run

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The tests use synthetic maps and in-memory images. They cover the public error contract, numeric ID binding, missing records, deferred image loading, ground bounds, wall and event ordering, battlefield depth and SDL output.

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

### Draw a frame

Include `<kys/map_effects.hpp>` for the renderer. The C++ namespace and CMake target are both `kys::map_effects`. A host that wants the optional command-line parser can include `<kys/map_effects/cli.hpp>` separately.

```cpp
#include <kys/map_effects.hpp>

namespace fx = kys::map_effects;

fx::DrawResult drawWorld(fx::Renderer& renderer, fx::MapTarget& target,
    const fx::WorldMap& map, const fx::SpriteGroup& sprites, fx::HdPack& art,
    const fx::Environment& environment, const fx::EnvironmentOptions& settings)
{
    const fx::RenderContext context{ sprites, art, environment, settings, target };
    const fx::Camera camera{ .row = 267, .column = 220, .width = 640, .height = 360, .density = 4 };
    return renderer.drawWorld(map, context, camera, 2515);
}
```

Camera dimensions and pixel shifts are logical units. The density is 1, 2 or 4. An omitted actor draws the terrain alone. For scenes, pass `{ terrain, palette, origin }` and a `SceneActor` with the picture, depth, elevation and optional scripted position. For battles, draw the terrain first. Call `renderer.bindBattleDepth(actor)` to attach the current full and coarse depth buffers and camera offset to each fighter or effect. It returns `false` if depth is unavailable.

| Result | What the host should do |
| --- | --- |
| `DrawResult::Ready` | The target received a frame. Draw the UI and present. |
| `DrawResult::Pending` | Keep the outgoing frame and request another draw. This only occurs when deferring the first world frame. |
| `DrawResult::Fallback` | Use the host renderer for this view. No frame was submitted. |

### Host responsibilities

1. Open [HdPack](include/kys/map_effects/artwork.hpp) with the game root. Loose files work by default. [ArtworkIO](include/kys/map_effects/artwork_io.hpp) optionally supplies bytes from ZIP files and scheduling hints for web bundles. All file reads run on the caller's thread.
2. Bind the host's numbered images by bank and integer ID. `numberedTile(MapKind::World, id)` reads optional `resource/mmap/index.json` metadata from a version 2 pack. Scene and battle share `smap` when `usesSceneTilesForBattle()` is true. Pass the same sprite group to both terrain builders. A pack that declares separate `battle` terrain keeps its own IDs, including gaps. A missing record returns `nullptr`. Hosts can also provide a numbered `HdRecord` with its own image, scale and pivot. Omit the size to check masks only when the image is sampled. A biome kit without a battle table uses scene materials for the whole bank.
3. Pass the five packed world planes as [WorldMap](include/kys/map_effects/geometry.hpp). For scene and battle maps call `TerrainCache::configure`, then `buildScene` or `buildBattle` when the layout changes. Update animated event pictures with `updateEvents`. The raw map words hold doubled IDs. Coordinates are row then column. Logical tile size is 36 × 18. The record pivot is zero-based and measured in logical pixels. A standard KYS-CPP offset is one-based and measured in physical pixels.
4. Set `EnvironmentOptions::directory` to the mod's `biomes` directory and call `Environment::open`. Biome textures carry data in their color channels. Use lossless WebP with exact alpha or PNG. For each field the loader prefers `.webp` and looks for `.png` if absent. Keep the environment, artwork, terrain, and sprite storage alive until [Renderer](include/kys/map_effects/renderer.hpp) stops. On a settings change reset the scroll cache and call `Environment::setOptions`.
5. Construct [SdlMapTarget](include/kys/map_effects/sdl_target.hpp) with an `SDL_Renderer&` that outlives it. Set its `output` rectangle in destination pixels when the viewport changes. A host with a deferred render queue can implement [MapTarget](include/kys/map_effects/target.hpp). The data in `PageView` is borrowed during `submit`. Copy what the queue needs before returning.
6. Keep the renderer across frames. Switching to a different `WorldMap` or `TerrainCache` selects a new page. Call `reset()` after editing a `WorldMap` in place and before changing sprite storage or releasing a pack. A depth view expires on the next draw or reset.

### Streaming terrain to SDL

Use `terrainDensity(output, view, target.maxTextureSide())` to choose the 2× or 4× raster for a physical output and logical viewport. This accounts for the linear filtering border and avoids 4× supersampling at up to 1080p on WebGL and machines with two or fewer available CPU cores. The artwork stays at 4×.

`SdlMapTarget` keeps the current terrain on the GPU. A pan uploads the newly exposed strips and the changed traveller footprint. The renderer can also stage a predicted page over several frames. If the camera reaches it early, the first visible frame fills the missing rows. No game-side prefetch loop is needed.

Hosts with a deferred drawing queue can use [SdlPageStream](include/kys/map_effects/sdl_page_stream.hpp) directly. Keep one stream per SDL renderer. Pass the current `PageView` to `update`, then draw `texture()` with `source()` as the source rectangle. The texture can be larger than the viewport. Draw weather, lamps and UI over that crop. Forward staging requests to `stage` once per frame and report `canStage` and `staged` to the map renderer. Destroy the stream before the SDL renderer.

Page and patch surfaces contain straight ARGB8888 pixels. A nonzero revision identifies immutable content, even when two revisions reuse one surface. A zero revision forces a fresh upload. The stream borrows pixels only for the duration of a call. A failed visible upload returns `false` and sets the SDL error. A failed prediction leaves the visible texture intact.

### Numbered map animation

A loose map group can contain `154.webp` or a sequence beginning with `154_0.webp`. The single file wins. A sequence stops at the first missing frame or after ten pictures. Use the same canvas and pivot throughout the sequence. One tile ID addresses the offsets, masks and biome data for every frame. There is no animation manifest.

An archive host that already indexes texture groups sets `HdRecord::image` to the first frame and `animationFrames` to its count. A single image has a count of zero. `Renderer` samples the clock once per draw at 100 ms intervals. Use `fixedTime` for reproducible captures. For direct drawing, call `HdPack::setAnimationTime(ms)` before sampling the map. The samples retain the selected frame while a worker uses the previous one.

### Numbered fighter groups

For 4× packs, `HdPack::hasNumberedFighters()` selects the installed collection once. Load a head with `numberedFighters(head)` and retain its `FighterGroup` for the battle. Each registered head has a `fight/fightNNN/anchors.json`. Its `frames` array gives the five action counts per direction. Store the four directions consecutively and use zero for a missing action.

Dragon stores optional standing poses in `fight/stances/`. They are separate from terrain even when their IDs overlap. Call `bind("battle", {}, {}, actors)` on an empty sprite group to use numbered poses without a WMP archive. An overlay containing only standing poses leaves the base attack collection selected.

The same file supplies logical `x`, `y` pivots, `scale` and optional `feet` for each numbered drawing. The pack owns these records. An unregistered head has an empty group. Missing or inconsistent HD metadata for a registered head raises `Error` with the filename. The library never opens a legacy fighter table.

Hosts that manage their own texture groups can call `parseFighterAnchors(json, head)` independently of a manifest. It returns `std::expected<FighterAnchors, ErrorCode>`. In a contacts-only file `frames` is empty, leaving action timing to the host. A present table must describe exactly the supplied four-direction strip.

### Handle failures

Use [Error](include/kys/map_effects/error.hpp) for library failures. It derives from `std::system_error`, so existing handlers for `std::runtime_error` still work. Its category is `kys.map_effects`. Branch on `code()` and use `what()` for diagnostics. Exceptions from host callbacks and allocation failures propagate unchanged.

```cpp
try {
    environment.open(settings);
} catch (const fx::Error& error) {
    if (error.code() != fx::ErrorCode::NotFound) throw;
    // The host can disable optional effects for this mod.
}
```

| Code | Meaning |
| --- | --- |
| `InvalidArgument` | Invalid dimensions, density or incompatible options |
| `NotFound` | A required file is absent |
| `ReadFailed` | A file cannot be read or exceeds a read limit |
| `InvalidMetadata` | A required index is malformed or inconsistent |
| `UnsupportedVersion` | The required index uses a different format version |
| `InvalidImage` | A required biome image cannot be decoded or has invalid dimensions or material codes |
| `RenderFailed` | An SDL operation failed while preparing or submitting a frame |
| `NotReady` | A preview depth buffer is not available yet |

`previewDepth(width, height)` is non-throwing and returns `std::expected<DepthView, std::error_code>`. Check the result before reading the view. Row `y` starts at `y * view.stride` in `view.samples`. Retry `NotReady` and correct the requested crop for `InvalidArgument`. Automatic pack discovery skips unavailable optional packs. An explicitly requested pack either mounts completely or throws, leaving the object available for retry.

See [api_tests.cpp](tests/api_tests.cpp) for the public contract and [map_tests.cpp](tests/map_tests.cpp) for a working software target. The [modding guide](https://github.com/fyt000/kys-dragon/blob/main/docs/artwork/PORTING.md) explains the optional sidecars and image masks.

## Origin

Extracted from [KYS Dragon](https://github.com/fyt000/kys-dragon/tree/e2d77b0f25ed76f99bdcd9c1f66cff76ee9cf9f9) and its SDL integration for KYS-CPP. The [MIT license](LICENSE) covers this library's source. Supply game resources separately under their own terms.
