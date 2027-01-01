#pragma once
#include <kys/map_effects/environment.hpp>
#include <kys/map_effects/geometry.hpp>
#include <kys/map_effects/colors.hpp>
#include <kys/map_effects/error.hpp>
#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace kys::map_effects
{
class HdPack;
class TerrainCache;
class MapTarget;

// Choose a 2x or 4x raster for a logical viewport and physical output.
// A positive texture limit includes the filtering border on both sides.
int terrainDensity(SDL_Point output, SDL_Point view, int maxTextureSide = 0);

// Positions are map cells in packed row/column order. Size and shift are
// logical pixels. Density is 1, 2 or 4 raster pixels per logical pixel.
struct Camera
{
    int row = 0, column = 0;
    int width = 0, height = 0;
    int density = 2;
    Point shift{ };
};

// Hosts own these resources. Keep the sprite storage and the environment
// alive until reset() has joined any work that samples them.
struct RenderContext
{
    const SpriteGroup& sprites;
    HdPack& artwork;
    const Environment& environment;
    const EnvironmentOptions& options;
    MapTarget& target;
};

struct TerrainView
{
    TerrainCache& terrain;
    const DosPalette& palette;
    Point origin{ };
};

struct SceneActor
{
    int picture = -1;
    int depth = 0;
    int elevation = 0;
    std::optional<Point> position;    // Optional scripted (row, column) independent of the camera.
};

enum class DrawResult
{
    Ready,      // A complete frame was submitted to the target.
    Pending,    // A deferred first page is loading. Keep the outgoing frame.
    Fallback    // Use the host's ordinary map drawing for this view.
};

struct DepthView
{
    std::span<const int16_t> samples;
    int stride = 0;    // Distance between row starts, in samples.
};

// World ground is painted in traversal order, then buildings and traveller
// use the original depth partition. Optional padding is measured in cells.
struct WorldLayers
{
    int actor = -1;
    bool ground = true;
    int marginX = 0, marginY = 0;
    const Environment* environment = nullptr;
    HdPack* artwork = nullptr;    // Only needed for buildings with no indexed size.
};

[[nodiscard]] std::vector<WorldPlacement> worldPlacements(
    const WorldMap& map, const SpriteGroup& sprites, Camera camera, WorldLayers layers = { });

// A single page cache, lighting clock, worker and presenter for travelling
// through the world, scenes and battles. The sources differ only in placement and depth.
class Renderer
{
public:
    explicit Renderer(bool backgroundJobs = true);
    ~Renderer();
    // Different map objects select their own pages. Reset after editing a
    // WorldMap in place or before releasing any borrowed sprite storage.
    void reset() noexcept;
    void setOverlayOpen(bool open);
    bool reduceTerrainDensity() const;
    // A picture of -1 draws terrain alone. Unavailable actors, disabled
    // effects or unsupported views return Fallback without submitting.
    // Only a transition with an outgoing frame should defer the first world draw.
    [[nodiscard]] DrawResult drawWorld(
        const WorldMap& map, const RenderContext& context, Camera camera, int picture = -1, bool defer = false);
    [[nodiscard]] DrawResult drawScene(
        TerrainView view, const RenderContext& context, Camera camera, SceneActor actor = { });
    [[nodiscard]] DrawResult drawBattle(TerrainView view, const RenderContext& context, Camera camera);
    [[nodiscard]] bool hasBattleDepth() const noexcept;
    // Attach both depth grids and the current camera offset to this draw.
    // False leaves the draw untouched. Consume it before the next draw or reset.
    [[nodiscard]] bool bindBattleDepth(HdDraw& draw) const noexcept;

    // The returned crop is borrowed until the next draw or reset. A moving page
    // may return ErrorCode::NotReady. Invalid sizes return ErrorCode::InvalidArgument.
    [[nodiscard]] std::expected<DepthView, std::error_code> previewDepth(int width, int height) const noexcept;
    void addBattleFighter(SpriteDraw& draw, std::span<const std::array<float, 2>> feet);
    void addBattleEffect(int x, int y, const EffectAccent& accent);
    [[nodiscard]] Forecast forecast() const;

    Weather weather() const { return forecast().next; }

    [[nodiscard]] bool active() const;
    // Hosts with numbered animation sequences can skip invalidation when
    // none of their frames belong to the current or incoming page.
    [[nodiscard]] bool usesSprite(const CachedSprite& sprite) const;

private:
    bool backgroundJobs;
    struct Impl;
    std::unique_ptr<Impl> impl;
};

int sceneActorAlpha(int x, int foot, int depth, const int16_t* blocks, int w, int h, int scale);
}
