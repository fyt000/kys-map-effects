#pragma once
#include "kys_render_stats.h"

namespace kysppc
{
class Environment;
struct EnvironmentOptions;
struct RainLayer;
struct NightLights;
struct CaveLayer;

// The host controls the frame, viewport, UI and swap. All page data and
// overlays are borrowed for this submission. A revision of zero is transient.
class MapTarget
{
public:
    virtual ~MapTarget() = default;
    RenderStats stats;
    virtual void mapPage(SDL_Surface* page, SDL_Rect view, SDL_Surface* patch, SDL_Rect source, SDL_Rect destination,
        uint64_t revision, SDL_Color sky, uint64_t patchRevision, const RainLayer* rain, const NightLights* lights,
        SDL_Rect lightView, const CaveLayer* cave) = 0;
    virtual void setBattleContacts(Environment*, const EnvironmentOptions&) { }
    virtual void stageMapPage(SDL_Surface*, SDL_Rect, uint64_t) { }
    virtual bool canStagePage(uint64_t) const { return false; }
    virtual bool pageStaged(uint64_t) const { return false; }
};
}
