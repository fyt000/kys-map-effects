#include <kys/map_effects/sdl_page_stream.hpp>
#include <kys/map_effects/error.hpp>
#include <kys/map_effects/pixels.hpp>
#include <algorithm>
#include <utility>

namespace kys::map_effects
{
namespace
{
bool validCrop(SDL_Surface* image, SDL_Rect rect)
{
    return image && image->format == SDL_PIXELFORMAT_ARGB8888 && rect.w > 0 && rect.h > 0 && rect.x >= 0 && rect.y >= 0
        && rect.x <= image->w - rect.w && rect.y <= image->h - rect.h;
}
}

bool SdlPageStream::Slot::fit(SDL_Renderer& renderer, SDL_Surface* page, SDL_Rect view, int limit, SDL_Rect& visible)
{
    // Include the filter taps just outside the visible crop.
    const SDL_Rect bounds{ 0, 0, page->w, page->h };
    const SDL_Rect padded{ view.x - 1, view.y - 1, view.w + 2, view.h + 2 };
    const int w = std::min(page->w, limit), h = std::min(page->h, limit);
    if (!SDL_GetRectIntersection(&padded, &bounds, &visible) || visible.w > w || visible.h > h)
    {
        revision = 0;
        return SDL_SetError("Map viewport exceeds the SDL texture limit");
    }
    if (!texture || texture->w != w || texture->h != h)
    {
        revision = 0;
        TextureHandle fresh;
        fresh = SDL_CreateTexture(&renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (!fresh || !SDL_SetTextureScaleMode(fresh, SDL_SCALEMODE_LINEAR)
            || !SDL_SetTextureBlendMode(fresh, SDL_BLENDMODE_NONE))
            return false;
        texture = std::move(fresh);
    }
    // A 4x page can exceed the GPU limit even though its crop fits.
    // Recenter the window only when the camera crosses its edge.
    if (!revision || visible.x < origin.x || visible.x + visible.w > origin.x + w || visible.y < origin.y
        || visible.y + visible.h > origin.y + h)
    {
        origin = { std::clamp(visible.x - (w - visible.w) / 2, 0, page->w - w),
            std::clamp(visible.y - (h - visible.h) / 2, 0, page->h - h) };
        revision = 0;
    }
    return true;
}

// Native drivers can consume the source pitch directly. On WebGL
// reuse one tight buffer instead of making GLES repack each strip.
bool SdlPageStream::upload(SDL_Texture* texture, SDL_Rect dst, SDL_Surface* image, int x, int y, RenderStats& stats)
{
    const auto* pixels = argbRow(image, y) + x;
#ifdef __EMSCRIPTEN__
    if (image->pitch != dst.w * 4)
    {
        const auto count = size_t(dst.w) * dst.h;
        if (scratch.size() < count) scratch.resize(count);
        for (int i = 0; i < dst.h; ++i)
            std::copy_n(argbRow(image, y + i) + x, dst.w, scratch.data() + size_t(i) * dst.w);
        return stats.update(texture, &dst, scratch.data(), dst.w * 4);
    }
#endif
    return stats.update(texture, &dst, pixels, image->pitch);
}

// Keep the backing page immutable. A plain pan strip or an actor-only
// change can be uploaded directly. Merge mixed strips in one update.
bool SdlPageStream::updateRegion(const PageView& map, SDL_Rect area, SDL_Rect actor, RenderStats& stats)
{
    if (area.w <= 0 || area.h <= 0) return true;
    constexpr int maxStripPixels = 1024 * 1024;
    const int rows = std::max(1, maxStripPixels / area.w);
    const int end = area.y + area.h;
    for (int first = area.y; first < end; first += rows)
    {
        const int count = std::min(rows, end - first);
        const SDL_Rect source{ area.x, first, area.w, count };
        const SDL_Rect strip{ area.x - current.origin.x, first - current.origin.y, area.w, count };
        SDL_Rect part;
        if (!SDL_GetRectIntersection(&source, &actor, &part))
        {
            if (!upload(current.texture, strip, map.page, area.x, first, stats)) return false;
        }
        else if (SDL_RectsEqual(&source, &part))
        {
            if (!upload(current.texture, strip, map.patch, map.source.x + part.x - actor.x,
                    map.source.y + first - actor.y, stats))
                return false;
        }
        else
        {
            const auto size = size_t(area.w) * count;
            if (scratch.size() < size) scratch.resize(size);
            for (int y = first; y < first + count; ++y)
                std::copy_n(argbRow(map.page, y) + area.x, area.w, scratch.data() + size_t(y - first) * area.w);
            for (int y = part.y; y < part.y + part.h; ++y)
            {
                auto* dst = scratch.data() + size_t(y - first) * area.w;
                const auto* src = argbRow(map.patch, map.source.y + y - actor.y);
                std::copy_n(src + (map.source.x + part.x - actor.x), part.w, dst + (part.x - area.x));
            }
            if (!stats.update(current.texture, &strip, scratch.data(), area.w * 4)) return false;
        }
    }
    return true;
}

int SdlPageStream::maxTextureSide(SDL_Renderer& renderer)
{
    if (!limit)
    {
        const auto props = SDL_GetRendererProperties(&renderer);
        const auto maxSide = SDL_GetNumberProperty(props, SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 0);
        limit = maxSide > 0 ? int(maxSide) : 4096;
    }
    return limit;
}

bool SdlPageStream::update(SDL_Renderer& renderer, const PageView& frame, RenderStats& stats)
{
    const auto& view = frame.view;
    if (!validCrop(frame.page, view)) throw Error(ErrorCode::InvalidArgument, "Invalid map viewport");
    SDL_Rect actor{ };
    if (frame.patch && !SDL_RectEmpty(&frame.source))
    {
        if (!validCrop(frame.patch, frame.source)) throw Error(ErrorCode::InvalidArgument, "Invalid actor patch");
        actor = { view.x + frame.destination.x, view.y + frame.destination.y, frame.source.w, frame.source.h };
    }
    if (next.revision && next.revision == frame.revision)
    {
        std::swap(current, next);
        next.revision = 0;
        patchRevision = 0;
        previousActor = { };
    }
    SDL_Rect visible, overlap;
    if (!current.fit(renderer, frame.page, view, maxTextureSide(renderer), visible)) return false;
    // A partial write must never be mistaken for a valid cached image.
    const auto old = std::exchange(current.revision, 0);
    if (old && old == frame.revision && SDL_GetRectIntersection(&current.uploaded, &visible, &overlap))
    {
        // Only the newly exposed strips and the traveller's old and new
        // footprints can differ. Keep the backing page immutable.
        const int right = overlap.x + overlap.w, bottom = overlap.y + overlap.h;
        const bool same
            = frame.patchRevision && frame.patchRevision == patchRevision && SDL_RectsEqual(&previousActor, &actor);
        SDL_Rect both{ }, dirty;
        SDL_GetRectUnion(&previousActor, &actor, &both);
        if (!updateRegion(frame, { visible.x, visible.y, visible.w, overlap.y - visible.y }, actor, stats)
            || !updateRegion(frame, { visible.x, bottom, visible.w, visible.y + visible.h - bottom }, actor, stats)
            || !updateRegion(frame, { visible.x, overlap.y, overlap.x - visible.x, overlap.h }, actor, stats)
            || !updateRegion(frame, { right, overlap.y, visible.x + visible.w - right, overlap.h }, actor, stats)
            || (!same && SDL_GetRectIntersection(&both, &overlap, &dirty) && !updateRegion(frame, dirty, actor, stats)))
            return false;
    }
    else if (!updateRegion(frame, visible, actor, stats))
        return false;
    current.revision = frame.revision;
    patchRevision = frame.patchRevision;
    current.uploaded = visible;
    previousActor = actor;
    crop = { float(view.x - current.origin.x), float(view.y - current.origin.y), float(view.w), float(view.h) };
    return true;
}

bool SdlPageStream::canStage(uint64_t revision) const
{ return current.texture && current.revision && (!revision || revision != failedRevision); }

bool SdlPageStream::staged(uint64_t revision) const
{ return revision && next.revision == revision && next.uploaded.h == stagingHeight; }

void SdlPageStream::stage(
    SDL_Renderer& renderer, SDL_Surface* page, SDL_Rect view, uint64_t revision, RenderStats& stats)
{
    if (!revision || revision == current.revision || !canStage(revision)) return;
    if (next.revision != revision) next.revision = 0;
    SDL_Rect visible;
    if (!validCrop(page, view) || !next.fit(renderer, page, view, limit, visible))
    {
        failedRevision = revision;
        next.revision = 0;
        return;
    }
    // Keep uploading the original prediction while the camera moves.
    // A partial handoff reuses the completed rows and fills any exposed strips.
    auto& done = next.uploaded;
    if (!next.revision)
    {
        next.revision = revision;
        done = { visible.x, visible.y, visible.w, 0 };
        stagingHeight = visible.h;
        constexpr int budgetPixels = 768 * 1024;
        const int slices = (visible.w * visible.h + budgetPixels - 1) / budgetPixels;
        sliceRows = (visible.h + slices - 1) / slices;
    }
    const int count = std::min(sliceRows, stagingHeight - done.h);
    if (!count) return;
    const int first = done.y + done.h;
    const SDL_Rect strip{ done.x - next.origin.x, first - next.origin.y, done.w, count };
    if (!upload(next.texture, strip, page, done.x, first, stats))
    {
        failedRevision = revision;
        next.revision = 0;
        return;
    }
    done.h += count;
}
}
