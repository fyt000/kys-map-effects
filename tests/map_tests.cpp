#include <kys/map_effects.hpp>
#include <kys/map_effects/cli.hpp>
#include <algorithm>
#include <cstdio>
#include <stdexcept>

using namespace kys::map_effects;

namespace
{
void check(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

int localReads = 0, remoteReads = 0;

std::optional<std::string> fixture(const std::string& path)
{
    if (path == "test/resource/pack.json") return R"({"version":2,"logicalTile":[36,18],"banks":{"world":3}})";
    if (path == "test/resource/mmap/index.json")
        return R"({"version":1,"bank":"world","sprites":[
            {"id":2,"x":0,"y":0,"scale":1,"image":"mmap/2.png"},
            {"id":1,"x":0,"y":0,"scale":1,"source":17,"image":"mmap/1.png"},
            {"id":4,"x":0,"y":0,"scale":1,"image":"mmap/3.png"}]})";
    if (path == "test/resource/mmap/2.png") ++remoteReads;
    if (path == "test/resource/mmap/1.png")
    {
        ++localReads;
        // One RGB pixel, decoded by SDL_image without any external files.
        const unsigned char bmp[58]
            = { 'B', 'M', 58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24 };
        return std::string(reinterpret_cast<const char*>(bmp), sizeof(bmp));
    }
    return std::string{ };
}

void worldTest()
{
    check(cycleTime(0) == cycleTime(720000) && cycleTime(0) < cycleTime(60000), "day and night clock");
    HdPack pack({ .archive = fixture });
    pack.open("test/", std::nullopt);
    SpriteGroup sprites(5);
    for (int i = 0; i < 5; ++i) sprites[i].hd = pack.numberedTile(MapKind::World, i);
    check(sprites[1].hd && sprites[2].hd, "numbered sprites bind by ID");
    check(!sprites[0].hd && !sprites[3].hd && !sprites[4].hd, "holes and redirected IDs must be ignored");
    check(!pack.numberedTile(MapKind::Scene, 1), "banks must be independent");
    auto map = std::make_unique<WorldMap>();
    map->building[25][30] = mapPicture::encode(1);
    map->building[410][400] = mapPicture::encode(2);
    const auto view = worldPlacements(*map, sprites, { 25, 30, 640, 360 }, { .ground = false, .artwork = &pack });
    check(view.size() == 1 && view[0].id == 1 && view[0].row == 25 && view[0].column == 30, "local sort without sizes");
    check(localReads == 1 && !remoteReads, "offscreen building decoded");
    check(pack.sample(sprites[1]).image && localReads == 1, "image was not cached");
}

void terrainTest()
{
    scene::Tiles tiles{ };
    tiles[scene::Ground][0][0] = 2;
    tiles[scene::Building][10][11] = 4;
    scene::Grid visual;
    check(expandGroundTiles(tiles, visual, true) == GroundMode::Open, "open map classified as interior");
    check(visual[63][63] == 2 && tiles[scene::Ground][63][63] == 0, "ground expansion changed gameplay");
    TerrainCache cache;
    Environment environment;
    HdPack pack;
    SpriteGroup sprites(3);
    cache.configure(320, 180, 2);
    for (auto& row : tiles[scene::Event])
        for (auto& event : row) event = -1;
    tiles[scene::Event][10][11] = 3;
    tiles[scene::Elevation][10][11] = 6;
    sprites[2].surface = SDL_CreateSurface(8, 10, SDL_PIXELFORMAT_ARGB8888);
    cache.buildScene(tiles, 1, sprites, pack, environment);
    auto layout = cache.layoutRevision();
    scene::EventTable events{ };
    events[3][scene::EventPicture] = 4;
    cache.updateEvents(sprites, events);
    MapPlan plan;
    cache.resolve(plan, pack, { -160, 0, 320, 360 }, 0, 0, { }, false);
    check(plan.draws.size() == 2 && plan.draws.front().layer == DrawLayer::Building
            && plan.draws.back().layer == DrawLayer::Event,
        "incorrect event order");
    check(plan.draws.front().y == iso::y(10, 11) - 6 && plan.draws.back().y == plan.draws.front().y,
        "event and supporting wall disagree on elevation");
    events[3][scene::EventPicture] = 0;
    cache.updateEvents(sprites, events);
    cache.resolve(plan, pack, { -160, 0, 320, 360 }, 0, 0, { }, false);
    check(plan.draws.size() == 1 && layout == cache.layoutRevision(), "event changed static layout");
    battle::Terrain field{ };
    field[scene::Ground][3][7] = 2;
    field[scene::Building][9][8] = 4;
    cache.buildBattle(field, sprites, pack, environment);
    cache.resolve(plan, pack, { -160, 0, 320, 360 }, 0, 0, { }, false);
    check(plan.draws.size() == 1 && plan.draws.front().depth == scene::depth(9, 8) && plan.draws.front().building
            && plan.draws.front().blocks,
        "incorrect battle depth");
    check(scene::depth(2, 3) > scene::depth(3, 2), "incorrect diagonal order");
}

void targetTest()
{
    SurfaceHandle page, screen, actor;
    page = SDL_CreateSurface(32, 16, SDL_PIXELFORMAT_ARGB8888);
    actor = SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_ARGB8888);
    screen = SDL_CreateSurface(40, 24, SDL_PIXELFORMAT_ARGB8888);
    check(page && actor && screen, "test surfaces");
    SDL_FillSurfaceRect(page, nullptr, 0xffff0000);
    SDL_FillSurfaceRect(actor, nullptr, 0xff00ff00);
    SDL_FillSurfaceRect(screen, nullptr, 0xff000000);
    RendererHandle renderer;
    renderer = SDL_CreateSoftwareRenderer(screen);
    check(renderer, "test renderer");
    SdlMapTarget target(*renderer.get());
    target.output = { 4, 4, 32, 16 };
    for (int pass = 0; pass < 2; ++pass)
        target.submit({ page, { 0, 0, 32, 16 }, actor, { 0, 0, 4, 4 }, { 3, 2, 4, 4 }, 1, { }, 1 });
    check(target.stats.uploads == 1, "stationary view reuploaded");
    check(SDL_FlushRenderer(renderer), "flush before reading the software target");
    auto pixel = [&](int x, int y)
    {
        return reinterpret_cast<const Uint32*>(screen->pixels)[screen->pitch / 4 * y + x];
    };
    check(pixel(0, 0) == 0xff000000 && pixel(4, 4) == 0xffff0000 && pixel(8, 7) == 0xff00ff00,
        "page, actor or target offset incorrect");
    target.submit({ page, { 0, 0, 32, 16 }, actor, { 0, 0, 4, 4 }, { 8, 2, 4, 4 }, 1, { }, 2 });
    check(SDL_FlushRenderer(renderer), "flush moving actor");
    check(pixel(8, 7) == 0xffff0000 && pixel(13, 7) == 0xff00ff00, "previous actor was not restored");
    check(target.stats.uploadBytes == (32 * 16 + 9 * 4) * 4, "actor motion uploaded the full page");
    target.submit({ page, { 0, 0, 32, 16 }, nullptr, { }, { }, 1 });
    check(SDL_FlushRenderer(renderer), "flush hidden actor");
    check(pixel(13, 7) == 0xffff0000 && target.stats.uploadBytes == (32 * 16 + 9 * 4 + 4 * 4) * 4,
        "removing the actor must restore only its area");
    check(drawHorizon(renderer, { 0, 0, 255, 255 }, target.output), "horizon");
    check(SDL_FlushRenderer(renderer), "flush horizon");
    check(pixel(0, 0) == 0xff000000 && (pixel(4, 4) & 255u) > 0 && pixel(4, 18) == 0xffff0000, "horizon bounds");
    check(SDL_LockSurface(page), "lock the source to force a failed blit");
    bool failed = false;
    try
    {
        target.submit({ page, { 0, 0, 32, 16 } });
    } catch (const Error& error) { failed = error.code() == ErrorCode::RenderFailed; }
    SDL_UnlockSurface(page);
    check(failed, "SDL failure was not reported as RenderFailed");
    target.submit({ page, { 0, 0, 32, 16 }, nullptr, { }, { }, 1 });
    check(target.stats.uploads == 4, "a failed texture write must invalidate the previous page");
    failed = false;
    try
    {
        target.submit({ page, { 1, 0, 32, 16 } });
    } catch (const Error& error) { failed = error.code() == ErrorCode::InvalidArgument; }
    check(failed, "invalid viewport was accepted");
}
}

int main()
{
    try
    {
        worldTest();
        terrainTest();
        targetTest();
        return 0;
    } catch (const std::exception& e)
    {
        std::fprintf(stderr, "%s (%s)\n", e.what(), SDL_GetError());
        return 1;
    }
}
