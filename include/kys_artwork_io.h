#pragma once
#include <SDL3/SDL.h>
#include <optional>
#include <string>

namespace kysppc
{
SDL_Surface* loadSurfaceFromFile(const std::string& path);
SDL_Surface* loadSurfaceFromMem(const char* bytes, int length);

enum class ArtworkStatus
{
    Ready,
    Loading,
    Failed
};

// Optional per-pack hooks. Ordinary files and SDL_image work out of the box.
// An archive returns nullopt for loose files and empty bytes for missing entries.
// Scheduling hints never replace the authoritative synchronous read.
struct ArtworkIO
{
    std::optional<std::string> (*archive)(const std::string& path) = nullptr;
    ArtworkStatus (*request)(const std::string& paths, bool speculative) = nullptr;
    bool (*ready)(const std::string& path) = nullptr;
    bool (*readAhead)() = nullptr;
};
}
