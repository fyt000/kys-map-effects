#pragma once
#include <kys/map_effects/environment.hpp>
#include <kys/map_effects/target.hpp>

namespace kys::map_effects
{
// Cubic falloff for sparks, quartic for window and lamp halos.
TextureHandle makeLightTexture(SDL_Renderer* device, bool halo, RenderStats& stats);
bool drawHorizon(SDL_Renderer* device, SDL_Color sky, SDL_FRect output, Uint8 opacity = 255);

// Draw to the active SDL target. The renderer belongs to the host and
// must outlive the cached textures. The target never presents a frame.
class SdlMapTarget final : public MapTarget
{
public:
    explicit SdlMapTarget(SDL_Renderer& renderer) : device(&renderer) { }

    SDL_Renderer& renderer() const noexcept { return *device; }

    void submit(const PageView& frame) override;

    void setBattleContacts(Environment* environment, const EnvironmentOptions& options) override
    {
        contacts = environment;
        lighting = options;
    }

    void drawFighter(SpriteDraw& actor, SDL_Color tint, uint8_t alpha);
    void drawAccent(const SpriteDraw& effect, uint8_t alpha);
    // A continuously moving battle camera may lie between two cell centers.
    SDL_FRect output{ };

private:
    SDL_Renderer* const device;
    SurfaceHandle canvas;
    TextureHandle texture, rainTexture, nightTexture, accentTexture;
    bool triedNightBlend = false;
    SDL_Rect previous{ };
    uint64_t pageId = 0, actorId = 0;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    Environment* contacts = nullptr;
    EnvironmentOptions lighting;
    SurfaceHandle actors;
    TextureHandle overlay;
};
}
