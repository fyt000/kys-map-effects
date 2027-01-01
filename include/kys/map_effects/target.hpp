#pragma once
#include <kys/map_effects/statistics.hpp>

namespace kys::map_effects
{
class Environment;
struct EnvironmentOptions;
struct RainLayer;
struct NightLights;
struct CaveLayer;

// The target may inspect the page, actor patch and overlays during submit().
// A deferred host must copy any data it needs after submit() returns.
struct PageView
{
    SDL_Surface* page = nullptr;
    SDL_Rect view{ };
    SDL_Surface* patch = nullptr;
    SDL_Rect source{ }, destination{ };
    uint64_t revision = 0;
    SDL_Color sky{ };
    uint64_t patchRevision = 0;
    const RainLayer* rain = nullptr;
    const NightLights* lights = nullptr;
    SDL_Rect lightView{ };
    const CaveLayer* cave = nullptr;
};

// The host controls the frame, viewport, UI and swap. All page data and
// overlays are borrowed for this submission. A revision of zero is transient.
class MapTarget
{
public:
    virtual ~MapTarget() = default;
    RenderStats stats;
    virtual void submit(const PageView& frame) = 0;

    // Contacts belong to the renderer's current battle page. Use them only
    // when compositing actors for this frame, before another draw or reset.
    virtual void setBattleContacts(Environment*, const EnvironmentOptions&) { }

    virtual void stageMapPage(SDL_Surface*, SDL_Rect, uint64_t) { }

    virtual bool canStagePage(uint64_t) const { return false; }

    virtual bool pageStaged(uint64_t) const { return false; }
};
}
