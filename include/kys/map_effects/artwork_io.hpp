#pragma once
#include <SDL3/SDL.h>
#include <functional>
#include <optional>
#include <string>

namespace kys::map_effects
{
// The caller owns the returned surface. A decode failure returns nullptr.
[[nodiscard]] SDL_Surface* loadSurfaceFromFile(const std::string& path);
[[nodiscard]] SDL_Surface* loadSurfaceFromMem(const char* bytes, int length);

enum class ArtworkStatus
{
    Ready,
    Loading,
    Failed
};

// Optional per-pack hooks. Ordinary files and SDL_image work out of the box.
// An archive returns nullopt for loose files and empty bytes for missing entries.
// request receives newline-separated paths. The caller owns any objects
// referenced by the hooks. Scheduling never replaces the synchronous read.
struct ArtworkIO
{
    std::function<std::optional<std::string>(const std::string& path)> archive;
    std::function<ArtworkStatus(const std::string& paths, bool speculative)> request;
    std::function<bool(const std::string& path)> ready;
    std::function<bool()> readAhead;
};
}
