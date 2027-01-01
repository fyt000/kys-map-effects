#include <kys/map_effects/statistics.hpp>
#include <format>

namespace kys::map_effects
{
void RenderStats::begin(SDL_Renderer* renderer)
{
    *this = { };
    if (renderer)
        if (const auto* name = SDL_GetRendererName(renderer)) driver = name;
}

// Count the submitted RGBA pixels, excluding row padding and driver copies.
void RenderStats::uploaded(int w, int h)
{
    uploadBytes += uint64_t(w) * h * 4;
    ++uploads;
}

bool RenderStats::update(SDL_Texture* texture, const SDL_Rect* area, const void* pixels, int pitch)
{
    if (!SDL_UpdateTexture(texture, area, pixels, pitch)) return false;
    uploaded(area ? area->w : texture->w, area ? area->h : texture->h);
    return true;
}

SDL_Texture* RenderStats::textureFrom(SDL_Renderer* renderer, SDL_Surface* image)
{
    auto* texture = SDL_CreateTextureFromSurface(renderer, image);
    if (texture) uploaded(texture->w, texture->h);
    return texture;
}

void RenderStats::add(const RenderStats& frame)
{
    if (path != frame.path) path = "mixed";
    if (!frame.fallback.empty()) fallback = frame.fallback;
    if (!frame.localFallback.empty()) localFallback = frame.localFallback;
    rasterNs += frame.rasterNs;
    uploadBytes += frame.uploadBytes;
    readbackBytes += frame.readbackBytes;
    uploads += frame.uploads;
    scratchSprites += frame.scratchSprites;
    quads += frame.quads;
    batches += frame.batches;
}

std::string RenderStats::json(unsigned frames) const
{
    return std::format(
        "{{\"driver\":\"{}\",\"hardware\":{},\"path\":\"{}\",\"fallback\":\"{}\",\"localFallback\":\"{}\","
        "\"cpuRasterMs\":{:.3f},\"uploadBytes\":{},\"readbackBytes\":{},\"uploads\":{:.2f},"
        "\"scratchSprites\":{:.2f},\"quads\":{:.2f},\"batches\":{:.2f}}}",
        driver, hardware(), path, fallback, localFallback, rasterNs / (1e6 * frames), uploadBytes / frames,
        readbackBytes / frames, double(uploads) / frames, double(scratchSprites) / frames, double(quads) / frames,
        double(batches) / frames);
}
}
