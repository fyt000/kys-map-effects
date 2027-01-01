#pragma once
#include <kys/map_effects/resource.hpp>
#include <kys/map_effects/target.hpp>
#include <vector>

namespace kys::map_effects
{
// Retain one visible crop and one predicted crop per SDL renderer. All
// surface coordinates are physical ARGB8888 pixels. No surfaces are retained.
class SdlPageStream
{
public:
    int maxTextureSide(SDL_Renderer& renderer);

    // On success, render source() from texture() with linear filtering.
    // A driver failure returns false and leaves the SDL error for the host.
    [[nodiscard]] bool update(SDL_Renderer& renderer, const PageView& frame, RenderStats& stats);

    // Upload one slice after drawing the current page. A prediction may
    // become visible before it finishes or be replaced after a turn.
    void stage(SDL_Renderer& renderer, SDL_Surface* page, SDL_Rect view, uint64_t revision, RenderStats& stats);
    bool canStage(uint64_t revision) const;
    bool staged(uint64_t revision) const;

    void cancelStaging() { next.revision = 0; }

    // A host may move the texture out to freeze a transition. The next
    // update acquires a fresh texture if the slot is still empty.
    TextureHandle& texture() { return current.texture; }

    const SDL_FRect& source() const { return crop; }

private:
    struct Slot
    {
        TextureHandle texture;
        uint64_t revision{ };
        SDL_Point origin{ };
        SDL_Rect uploaded{ };
        bool fit(SDL_Renderer& renderer, SDL_Surface* page, SDL_Rect view, int limit, SDL_Rect& visible);
    };

    Slot current, next;
    SDL_FRect crop{ };
    SDL_Rect previousActor{ };
    uint64_t patchRevision{ }, failedRevision{ };
    int limit{ }, stagingHeight{ }, sliceRows{ };
    std::vector<Uint32> scratch;

    bool upload(SDL_Texture* texture, SDL_Rect dst, SDL_Surface* image, int x, int y, RenderStats& stats);
    bool updateRegion(const PageView& frame, SDL_Rect area, SDL_Rect actor, RenderStats& stats);
};
}
