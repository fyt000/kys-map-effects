#include <kys/map_effects/artwork.hpp>
#include <kys/map_effects/environment.hpp>
#include <algorithm>

namespace kys::map_effects
{
namespace
{
GroundMode addGround(
    TerrainCache& terrain, const scene::Grid* tiles, const SpriteGroup& sprites, Point origin, bool battle, bool hd)
{
    const auto* base = sprites.empty() ? nullptr : sprites[0].hd;
    const bool blackBase = hd && base && (base->numberedTile || base->source == 752343475u);
    scene::Grid floor;
    const auto mode = expandGroundTiles(tiles, floor, blackBase);
    const int pad = hd && mode == GroundMode::Open ?
        terrain.width / (2 * iso::tileWidth) + terrain.height / (2 * iso::tileHeight) + 2 :
        0;
    for (int x = -pad; x <= scene::last + pad; ++x)
        for (int y = -pad; y <= scene::last + pad; ++y)
        {
            int num = mapPicture::decode(floor[std::clamp(x, 0, scene::last)][std::clamp(y, 0, scene::last)]);
            if (mode != GroundMode::Open && num <= 0)
            {
                if (mode != GroundMode::Ceiling) continue;
                // The ceiling sits 50 logical pixels above its foot. Preserve
                // the short floor return underneath it (three diagonal steps).
                for (int i = x; !num && i <= std::min(x + 3, scene::last); ++i)
                    for (int j = y; !num && j <= std::min(y + 3, scene::last); ++j)
                        if (tiles[scene::Ground][i][j] > 1) num = mapPicture::decode(tiles[scene::Ground][i][j]);
                if (num <= 0) continue;
            }
            if ((!battle || num > 0) && size_t(num) < sprites.size())
                terrain.add({ &sprites[num], origin.x + iso::x(x, y), origin.y + iso::y(x, y), 0, false, false });
        }
    return mode;
}
}

void TerrainCache::buildScene(const scene::Tiles& tiles, int id, const SpriteGroup& sprites, const HdPack& art,
    Environment& light, Point origin, bool expand, bool events)
{
    begin(false);
    const bool hd = art.hasBase() || (!sprites.empty() && sprites[0].hd && sprites[0].hd->numberedTile);
    const auto mode = expand ? addGround(*this, tiles, sprites, origin, false, hd) : GroundMode::Disabled;
    auto place = [&](int num, int x, int y, int z, DrawLayer layer, int shifted = -1)
    {
        if (size_t(num) >= sprites.size()) return;
        if (num == scene::ceilingMarker)
        {
            num = 0;
            y -= scene::ceilingLift;
        }
        Placement tile{ &sprites[num], x, y, z, false, layer != DrawLayer::Ground, layer };
        tile.shiftedCell = shifted;
        add(tile);
    };
    // The indexed renderer also visits level ground in the original pass.
    if (id >= 0 && (!hd || !expand))
        for (int i = 0; i < scene::side; ++i)
            for (int j = 0; j < scene::side; ++j)
            {
                int n = mapPicture::decode(tiles[scene::Ground][i][j]);
                if (n > 0 && tiles[scene::Elevation][i][j] <= 0)
                    place(n, origin.x + iso::x(i, j), origin.y + iso::y(i, j), 0, DrawLayer::Ground);
            }

    auto cell = [&](int i, int j)
    {
        const int x = origin.x + iso::x(i, j), y = origin.y + iso::y(i, j), z = scene::depth(i, j);
        const int rise = tiles[scene::Elevation][i][j];
        if (rise > 0) place(mapPicture::decode(tiles[scene::Ground][i][j]), x, y, z, DrawLayer::RaisedGround);
        const int wall = mapPicture::decode(tiles[scene::Building][i][j]);
        if (tiles[scene::Building][i][j] > 0)
            place(wall, x, y - rise, z, DrawLayer::Building, rise ? scene::index(i, j) : -1);
        if (tiles[scene::Upper][i][j] > 0)
        {
            const int n = mapPicture::decode(tiles[scene::Upper][i][j]);
            const bool mounted = wall > 0 && size_t(wall) < sprites.size() && size_t(n) < sprites.size()
                && light.wallHanging(sprites[wall].hd, sprites[n].hd);
            place(n, x, y - tiles[scene::UpperElevation][i][j], z, mounted ? DrawLayer::Mounted : DrawLayer::Upper,
                scene::index(i, j));
        }
        int event = tiles[scene::Event][i][j];
        if (events && unsigned(event) < scene::eventSlots) addEvent(event, x, y - rise, z);
    };
    // Preserve the diagonal traversal, including ties at a shared wall.
    if (id >= 0)
        for (int i = 0; i < scene::side; ++i)
        {
            cell(i, i);
            for (int j = i + 1; j < scene::side; ++j)
            {
                cell(j, i);
                cell(i, j);
            }
        }
    if (hd) selectTiles(art.tilesets("scene"), sprites, tiles, origin.x, origin.y, MapKind::Scene);
    if (light.active()) light.layout(tiles, sprites, MapKind::Scene, mode, id);
    finish();
}

void TerrainCache::buildBattle(const battle::Terrain& tiles, const SpriteGroup& sprites, const HdPack& art,
    Environment& light, Point origin, bool expand, bool lighting)
{
    begin(false);
    const bool hd = art.hasBase() || (!sprites.empty() && sprites[0].hd && sprites[0].hd->numberedTile);
    const auto mode = expand ? addGround(*this, tiles, sprites, origin, true, hd) : GroundMode::Disabled;
    for (int sum = 0; sum <= 2 * scene::last; ++sum)
        for (int i = scene::last; i >= 0; --i)
        {
            int j = sum - i;
            if (!scene::valid(i, j)) continue;
            const int x = origin.x + iso::x(i, j), y = origin.y + iso::y(i, j);
            const int floor = mapPicture::decode(tiles[scene::Ground][i][j]);
            if (!expand && floor > 0 && size_t(floor) < sprites.size()) add({ &sprites[floor], x, y, 0, false, false });
            const int wall = mapPicture::decode(tiles[scene::Building][i][j]);
            if (wall > 0 && size_t(wall) < sprites.size())
                add({ &sprites[wall], x, y, scene::depth(i, j), true, true, DrawLayer::Building });
        }
    if (hd)
        selectTiles(art.tilesets(art.usesSceneTilesForBattle() ? "scene" : "battle"), sprites, tiles, origin.x, origin.y,
            MapKind::Battle);
    if (light.active() && lighting) light.layout(tiles, sprites, MapKind::Battle, mode);
    finish();
}
}
