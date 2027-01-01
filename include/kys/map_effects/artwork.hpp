#pragma once
#include <kys/map_effects/options.hpp>
#include <kys/map_effects/artwork_io.hpp>
#include <kys/map_effects/error.hpp>
#include <kys/map_effects/geometry.hpp>
#include <kys/map_effects/colors.hpp>
#include <kys/map_effects/sprite.hpp>
#include <array>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace kys::map_effects
{
class Environment;

// Only world records need these samples after removing the indexed artwork.
struct WorldTileInfo
{
    int overviewIndex = -1;
    std::vector<std::array<int, 2>> coveredCells;
};

// Pivots and tile coordinates are logical, relative to the original map point.
// Numbered map tiles bind by bank and ID. Older packs and other banks retain
// their original archive checks.
struct HdRecord
{
    int id = -1;
    uint64_t source = UINT64_MAX;
    int x = INT32_MIN, y = INT32_MIN, scale = 0;
    std::string image, grid, occlusion;
    int period = 1;
    int width = 0, height = 0;    // optional physical size, for culling before decoding
    unsigned packIndex = 0;       // assigned by the loader, never taken from disk
    std::optional<std::vector<std::array<float, 2>>> feet;
    std::optional<EffectAccent> accent;
    // Only shared head IDs have alternate images. All inherit the base
    // registration, archive signature and pack root.
    std::shared_ptr<std::map<std::string, std::string, std::less<>>> portraits;
    // Fighter alternatives inherit the archive binding but have their own
    // crop, pivot and sole contacts.
    std::shared_ptr<std::map<std::string, HdRecord, std::less<>>> fighters;
    std::shared_ptr<WorldTileInfo> world;
    bool numberedTile = false;    // assigned by the loader, never taken from disk
    // Zero for a single image. Otherwise image names frame zero (e.g. smap/154_0.webp).
    unsigned animationFrames = 0;
    const HdRecord* fighter(std::string_view key) const;
};

// Regions describe neighborhoods of original map IDs. A rule changes only
// the source rectangle of an existing ground or object draw. No new placements.
struct HdRegion
{
    int id = -1, layer = scene::Ground, dx = 0, dy = 0, w = 1, h = 1;
};

struct HdRule
{
    std::vector<HdRegion> match;
    int dx = 0, dy = 0, w = 1, h = 1;
    int col = 0, row = 0;
    bool phaseX = false, phaseY = false;
};

struct HdTileset
{
    int id = -1, layer = scene::Ground, cols = 0, rows = 0;
    HdRecord art;
    std::vector<HdRule> rules;
};

// One count per action, in frames per direction. Each action stores four
// consecutive directions. The sprite records remain owned by the mounted pack.
struct FighterGroup
{
    std::array<int16_t, 5> frames{ };
    SpriteGroup sprites;
};

// Hosts with their own texture groups can parse an anchors.json directly.
// An older contacts-only file has no action table. HdPack requires a complete one.
struct FighterAnchors
{
    std::optional<std::array<int16_t, 5>> frames;
    std::vector<HdRecord> sprites;
};

[[nodiscard]] std::expected<FighterAnchors, ErrorCode> parseFighterAnchors(std::string_view json, int head);

class HdPack
{
public:
    HdPack() = default;

    explicit HdPack(ArtworkIO io) : io(std::move(io)) { }

    // With no path, discover optional packs under mod. An empty path
    // disables them. Explicit paths must load or throw Error. Once mounted
    // the pack owns its records for its lifetime, including across trim().
    void open(const std::string& mod, const std::optional<std::string>& path = std::nullopt,
        const CombatArtwork& combat = { }, int firstStance = 2553, int stanceEnd = 3501);

    bool enabled() const
    { return hasBase() || !packs[Fighters].root.empty() || !packs[Vfx].root.empty() || !packs[Portraits].root.empty(); }

    bool hasBase() const { return !packs[Base].root.empty(); }

    // A numbered pack with a scene bank and no separate battle terrain
    // uses the same SpriteGroup for both maps. Standing poses stay separate.
    [[nodiscard]] bool usesSceneTilesForBattle() const { return sharedTerrain; }

    void setDensity(int density);

    int density() const { return outputDensity; }

    // Freeze the file choice for one draw, including prefetch and all layers.
    // Renderer sets this automatically. Direct renderers set it once per frame.
    static constexpr uint64_t frameDuration = 100;

    void setAnimationTime(uint64_t ms) { animation = ms / frameDuration; }

    uint64_t animationTick() const { return animation; }

    void bind(
        const std::string& bank, const std::vector<int>& ends, const std::vector<uint8_t>& bytes, SpriteGroup& group);
    // Metadata for engines that already have their own numbered texture
    // banks. A missing tile returns nullptr. The pack owns the result.
    [[nodiscard]] const HdRecord* numberedTile(MapKind kind, int id);

    // Select the numbered format once at mount time. A head with no registered
    // group has no attack poses. A malformed registered group throws Error.
    [[nodiscard]] bool hasNumberedFighters() const { return fighterSource.has_value(); }

    [[nodiscard]] FighterGroup numberedFighters(int head);
    void prefetchWorld(const SpriteGroup& sprites, std::span<const WorldPlacement> tiles) const;
    ArtworkStatus prepareUiImage(
        const HdRecord& record, std::string_view portrait = { }, Uint64* iconDeadline = nullptr) const;
    void prefetchGroup(const SpriteGroup& sprites) const;
    void prefetchPoses(std::span<const HdRecord* const> poses) const;
    void prefetchPortrait(int id);

    // Optional work beyond the next page. The main thread alone owns the
    // file cache. A decoder can run on the compressed bytes in isolation.
    class Lookahead
    {
    public:
        Lookahead();
        ~Lookahead();
        void plan(const HdPack& pack, const SpriteGroup& sprites, std::span<const WorldPlacement> tiles);
        void advance(HdPack& pack, bool background, bool spare);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    HdSample sample(const CachedSprite& sprite, int mapX = 0, int mapY = 0, bool variants = false);
    HdSample sample(
        const HdRecord& record, int mapX = 0, int mapY = 0, bool variants = false, std::string_view portrait = { });
    std::span<const HdTileset> tilesets(const std::string& bank) const;
    void trim();

private:
    friend class TerrainCache;
    ArtworkIO io;
    template <class Range, class Select> void prefetch(Range&& placements, Select select) const;

    struct Page
    {
        std::shared_ptr<SDL_Surface> image;
        uint64_t access = 0;
        int divisor = 1;
    };

    enum Slot
    {
        Base,
        Fighters,
        Vfx,
        Portraits,
        SlotCount
    };

    std::span<const HdRecord> bank(Slot slot, const std::string& name);

    struct Source
    {
        std::string root;
        int version = 0;
        std::map<std::string, int> counts;
        std::map<std::string, std::vector<HdRecord>> indexes;
        // Retain measured physical bounds across page eviction. Animation
        // frames can share a record but have different image sizes.
        std::unordered_map<std::string, SDL_Point> dimensions;
    };

    std::array<Source, SlotCount> packs;
    int firstStance{ }, stanceEnd{ };

    std::optional<Slot> fighterSource;
    std::map<int, FighterAnchors> fighterBanks;
    bool sharedTerrain{ }, disableFighters{ }, disableVfx{ };
    std::map<std::string, std::vector<HdTileset>> sheets;
    std::unordered_map<std::string, Page> pages;
    static constexpr size_t budget = 96 * 1024 * 1024;
    size_t resident = 0;
    int outputDensity = 4;
    uint64_t tick = 0, animation = 0;
    std::shared_ptr<SDL_Surface> load(unsigned slot, const std::string& relative, int divisor);
};

// Tile selection and file reads finish on the caller. Both maps then have
// an ordered list of pinned samples in the same projected coordinate space.
// The worker may replay this list without accessing the game or the HD cache.
struct MapPlan
{
    struct Tile
    {
        const CachedSprite* sprite{ };
        HdSample hd;
        int x{ }, y{ }, depth{ };
        bool building{ }, blocks{ };
        DrawLayer layer = DrawLayer::Unspecified;
        int order = -1;          // Original traversal key before viewport culling.
        int shiftedCell = -1;    // Original 64x64 cell before elevation or wall-mount offsets.

        std::pair<int, int> cell() const
        {
            if (shiftedCell >= 0) return { shiftedCell / scene::side, shiftedCell % scene::side };
            return iso::cell(x, y);
        }

        bool touchesWorldPatch(SDL_Rect area) const;
    };

    struct Target
    {
        SDL_Surface* ground;
        SDL_Rect area;
        int scale;
        std::span<const SDL_Rect> clips;
        int16_t* blocks = nullptr;
        SDL_Surface* buildings = nullptr;
        int16_t emptyBlock = 0;
        bool depthOnly = false;
    };

    std::vector<Tile> draws;
    std::optional<uint64_t> animationTick;
    DosPalette palette{ };
    bool usesPalette{ }, usesLegacy{ };
    void queue(TileBatch& batch, const Target& target, Environment* environment, const HdDraw* actor = nullptr) const;
};

// The map is authored in a much larger logical space than the display. Keep
// lightweight placements for the whole map and rasterize a padded viewport.
class TerrainCache
{
public:
    struct Placement
    {
        const CachedSprite* sprite;
        int x, y, depth;
        bool building, blocks;
        DrawLayer layer = DrawLayer::Ground;
        const HdTileset* sheet = nullptr;
        int col = 0, row = 0;
        int shiftedCell = -1;
        bool operator==(const Placement&) const = default;
    };

    int density = 1;
    bool usesPalette = false;
    int width{ }, height{ };
    void configure(int w, int h, int pixelsPerUnit);
    // Prepare the static layout once. Change event pictures independently
    // with updateEvents(). Only visual ground extends beyond the map edges.
    void buildScene(const scene::Tiles& tiles, int id, const SpriteGroup& sprites, const HdPack& art,
        Environment& light, Point origin = { }, bool expand = true, bool events = true);
    void buildBattle(const battle::Terrain& tiles, const SpriteGroup& sprites, const HdPack& art, Environment& light,
        Point origin = { }, bool expand = true, bool lighting = true);
    void begin(bool animated);

    void add(Placement p) { placements.push_back(p); }

    void addEvent(int event, int x, int y, int depth);
    void updateEvents(const SpriteGroup& sprites, const scene::EventTable& objects);
    void selectTiles(std::span<const HdTileset> tilesets, const SpriteGroup& group, const scene::Grid* tiles,
        int originX, int originY, MapKind kind);
    void finish();

    uint64_t revision() const { return generation; }

    uint64_t layoutRevision() const { return layout; }

    uint64_t surfaceRevision() const { return surfaceRev; }

    bool animated() const { return animationTick.has_value(); }

    SDL_Rect colorRegion(SDL_Rect view) const;

    // When SDL draws the colors, retain the same resolved tiles for camera
    // changes and for a software retry if a render target cannot be made.
    struct Page
    {
        MapPlan tiles;
        SDL_Rect area;
    };

    SDL_Surface* ground() const { return base.image; }

    SDL_Surface* buildings() const { return battle ? upper.image.get() : nullptr; }

    const int16_t* depth() const { return blocks.empty() ? nullptr : blocks.data(); }

    const Page* pending() const { return deferred ? &*deferred : nullptr; }

    void ensureColor();

    void resolve(
        MapPlan& plan, HdPack& hd, SDL_Rect area, int originX, int originY, const DosPalette& palette, bool decorated);
    SDL_Rect render(HdPack& hd, MapKind kind, const DosPalette& palette, SDL_Rect view, SDL_Point origin,
        Environment* environment = nullptr, bool gpu = false);

private:
    struct EventSlot
    {
        size_t index;
        int event, y;
    };

    // The GPU uses just the dimensions and clip of each plane. Only
    // software painting allocates a full set of color pixels.
    struct Plane
    {
        std::unique_ptr<Uint32[]> pixels;
        SurfaceHandle image;
        void configure(int w, int h);
        void allocate();
    };

    static constexpr int marginX = 2 * iso::tileWidth, marginY = 2 * iso::tileHeight;
    Plane base, upper;
    bool battle{ };
    std::vector<int16_t> blocks;
    std::vector<EventSlot> events;
    std::vector<Placement> placements, previous;
    uint64_t generation{ }, layout{ }, surfaceRev{ };
    TileBatch batch;
    std::optional<Page> deferred;
    std::optional<uint64_t> animationTick;
    void rasterize(const Page& page, Environment* environment, bool depthOnly);
    SDL_Rect viewport{ };
    bool decorated = false;
};
}    // namespace kys::map_effects
