#include <kys/map_effects.hpp>
#include <kys/map_effects/cli.hpp>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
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

void sharedMapTest()
{
    auto read = [](const std::string& path) -> std::optional<std::string>
    {
        if (path == "shared/pack.json") return R"({"version":2,"logicalTile":[36,18],"banks":{"scene":1,"stances":1}})";
        if (path == "split/pack.json") return R"({"version":2,"logicalTile":[36,18],"banks":{"scene":1,"battle":1}})";
        if (path.ends_with("smap/index.json"))
            return R"({"version":1,"bank":"scene","sprites":[{"id":1,"x":0,"y":1,"scale":4,"image":"smap/1.webp"}]})";
        if (path == "shared/fight/stances/index.json")
            return R"({"version":1,"bank":"stances","sprites":[
                {"id":1,"x":0,"y":0,"scale":4,"image":"fight/stances/1.webp"}]})";
        if (path == "split/battle/index.json")
            return R"({"version":1,"bank":"battle","sprites":[{"id":2,"x":1,"y":2,"scale":4,"image":"battle/2.webp"}]})";
        return std::string{ };
    };
    HdPack shared({ .archive = read });
    shared.open("", "shared", { }, 1, 2);
    const auto* tile = shared.numberedTile(MapKind::Scene, 1);
    check(shared.usesSceneTilesForBattle() && tile && shared.numberedTile(MapKind::Battle, 1) == tile,
        "scene and battle should use one record");
    SpriteGroup actors;
    shared.bind("battle", { }, { }, actors);
    check(actors.size() == 2 && actors[1].hd && actors[1].hd->image == "fight/stances/1.webp" && actors[1].hd != tile,
        "a standing actor collided with a scene tile");
    HdPack overlay({ .archive = read });
    overlay.open("test/", std::nullopt, { .fighters = "shared" }, 1, 2);
    actors[1].hd = nullptr;
    overlay.bind("battle", { 0, 1 }, { 0 }, actors);
    check(actors[1].hd && actors[1].hd->image == "fight/stances/1.webp", "standing pose overlay was ignored");
    HdPack split({ .archive = read });
    split.open("", "split");
    check(!split.usesSceneTilesForBattle() && !split.numberedTile(MapKind::Battle, 1)
            && split.numberedTile(MapKind::Battle, 2),
        "an independent battle bank must preserve empty IDs");
}

void animationTest()
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("kys-map-animation-" + std::to_string(SDL_GetTicksNS()));
    const auto dir = root / "smap";
    check(fs::create_directories(dir), "temporary animation directory");
    std::ofstream(root / "pack.json") << R"({"version":2,"logicalTile":[36,18],"banks":{"scene":2}})";
    std::ofstream(dir / "index.json") << R"({"version":1,"bank":"scene","sprites":[
        {"id":1,"x":0,"y":0,"scale":1,"image":"smap/1.png"},
        {"id":2,"x":0,"y":0,"scale":1,"image":"smap/2_0.png"}]})";
    for (const auto* name : { "1_0.png", "1_1.png", "1_3.png", "2_0.png", "2_1.png", "2.png" })
        std::ofstream(dir / name, std::ios::binary) << *fixture("test/resource/mmap/1.png");
    HdPack art;
    art.open("", root.generic_string());
    const auto* animated = art.numberedTile(MapKind::Scene, 1);
    const auto* single = art.numberedTile(MapKind::Battle, 2);
    check(animated && animated->image == "smap/1_0.png" && animated->animationFrames == 2,
        "sequence must start at zero and stop at the first gap");
    check(single && single->image == "smap/2.png" && !single->animationFrames, "single image must take precedence");
    SpriteGroup sprites(3);
    sprites[1].hd = animated;
    TerrainCache cache;
    cache.configure(64, 64, 1);
    cache.begin(false);
    cache.add({ &sprites[1], 8, 8, 0, false, false });
    cache.finish();
    auto draw = [&](uint64_t ms)
    {
        art.setAnimationTime(ms);
        cache.render(art, MapKind::Battle, { }, { 0, 0, 64, 64 }, { });
        return art.sample(*animated).image;
    };
    const auto first = draw(0);
    const auto revision = cache.surfaceRevision();
    check(first && cache.animated() && draw(99) == first && revision == cache.surfaceRevision(), "early redraw");
    const auto second = draw(100);
    check(second && second != first && revision < cache.surfaceRevision(), "stationary camera froze a sequence");
    check(draw(200) == first && animated->image == "smap/1_0.png", "animation mutated the shared record");
    fs::remove_all(root);
}

void fighterTest()
{
    int reads = 0;
    auto read = [&](const std::string& path) -> std::optional<std::string>
    {
        ++reads;
        if (path == "test/resource/pack.json")
            return R"({"version":2,"logicalTile":[36,18],"banks":{"fight/8":8,"fight/9":4,"fight/10":4,"fight/11":4,"fight/12":4,"fight/13":4,"fight/14":4}})";
        if (path == "poses/pack.json") return R"({"version":2,"logicalTile":[36,18],"banks":{"battle":1}})";
        if (path == "poses/battle/index.json")
            return R"({"version":1,"bank":"battle","sprites":[
                {"id":2553,"x":0,"y":0,"scale":4,"image":"battle/stances/2553.webp"}]})";
        if (path.ends_with("fight008/anchors.json"))
            return R"({"version":1,"bank":"fight/8","frames":[0,1,0,0,1],"sprites":[
                {"id":0,"x":-3,"y":0,"scale":4},{"id":1,"x":-2,"y":0,"scale":4},
                {"id":2,"x":0,"y":1,"scale":4},{"id":3,"x":0,"y":1,"scale":4},
                {"id":4,"x":0,"y":1,"scale":4},{"id":5,"x":0,"y":1,"scale":4},
                {"id":6,"x":0,"y":1,"scale":4},{"id":7,"x":0,"y":1,"scale":4}]})";
        if (path.ends_with("fight009/anchors.json"))
            return R"({"version":1,"bank":"fight/9","frames":[1,0,0,0,0],"sprites":[
                {"id":0,"x":2,"y":4,"scale":4,"feet":[[1,2]]},{"id":1,"x":0,"y":0,"scale":4},
                {"id":2,"x":0,"y":0,"scale":4},{"id":3,"x":0,"y":0,"scale":4}]})";
        if (path.ends_with("fight010/anchors.json")) return R"({"frames":[0,1,0,0,0],"sprites":[]})";
        if (path.ends_with("fight011/anchors.json")) return R"({"sprites":[{"id":0,"feet":[]}]})";
        if (path.ends_with("fight013/anchors.json")) return R"({"frames":[1,2]})";
        if (path.ends_with("fight014/anchors.json")) return R"({"frames":[1,-1,1,0,0]})";
        check(!path.ends_with(".txt") && !path.ends_with(".ka"), "HD tried a legacy fighter table");
        return std::string{ };
    };
    HdPack pack({ .archive = read });
    pack.open("test/");
    check(pack.hasNumberedFighters(), "numbered group discovery");
    HdPack overlay({ .archive = read });
    overlay.open("test/", std::nullopt, { .fighters = "poses" });
    check(overlay.hasNumberedFighters() && overlay.numberedFighters(8).sprites.size() == 8,
        "a stance-only overlay hid the numbered attacks");
    const auto basic = pack.numberedFighters(8);
    check(basic.sprites.size() == 8 && basic.frames == std::array<int16_t, 5>{ 0, 1, 0, 0, 1 },
        "two four-direction actions");
    check(basic.sprites[0].hd->x == -3 && basic.sprites[0].hd->y == 0 && basic.sprites[1].hd->x == -2
            && basic.sprites[1].hd->y == 0 && basic.sprites[1].hd->image == "fight/fight008/1.webp",
        "logical pivots and standard image names");
    const auto extra = pack.numberedFighters(9);
    const auto* pose = extra.sprites.at(0).hd;
    check(pose && pose->x == 2 && pose->y == 4 && pose->feet && pose->feet->front()[1] == 2
            && pose->image == "fight/fight009/0.webp",
        "contacts and pivot must come from the same record");
    const auto old = parseFighterAnchors(R"({"sprites":[{"id":1,"feet":[[1,2]]}]})", 8);
    check(old && !old->frames && old->sprites[0].feet, "contact-only metadata invented action slots");
    const int cold = reads;
    check(pack.numberedFighters(8).sprites[0].hd == basic.sprites[0].hd && reads == cold, "fighter reloaded");
    check(pack.numberedFighters(7).sprites.empty(), "unregistered group acquired poses");
    for (int head : { 10, 11, 12, 13, 14 })
    {
        try
        {
            (void)pack.numberedFighters(head);
            check(false, "malformed registered fighter group accepted");
        } catch (const Error& e)
        {
            check(e.code() == (head == 12 ? ErrorCode::NotFound : ErrorCode::InvalidMetadata), "wrong fighter error");
        }
    }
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

    HdPack animated({ .archive = fixture });
    animated.open("test/");
    HdRecord frame = *animated.numberedTile(MapKind::World, 1);
    sprites[1].hd = &frame;
    cache.begin(false);
    cache.add({ &sprites[1], 1100, 540, 0, false, false });
    cache.finish();
    const int before = localReads;
    cache.resolve(plan, animated, { -160, 0, 320, 360 }, 0, 0, { }, true);
    check(localReads == before, "a frame entirely below the page was decoded");
    cache.resolve(plan, animated, { 1140, 520, 40, 40 }, 0, 0, { }, true);
    check(plan.draws.empty(), "a distant animation with unknown dimensions was counted as visible");
    cache.resolve(plan, animated, { 1080, 520, 40, 40 }, 0, 0, { }, true);
    check(plan.draws.size() == 1, "a visible animation was culled");
    check(localReads == before + 1, "the measured frame was reloaded");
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
    check(SDL_SetNumberProperty(SDL_GetRendererProperties(renderer), SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 32),
        "test texture limit");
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
    // Direct texture uploads can read locked surfaces. Exceed the renderer
    // limit to exercise the failed-upload path independent of the SDL backend.
    SurfaceHandle wide;
    wide = SDL_CreateSurface(33, 16, SDL_PIXELFORMAT_ARGB8888);
    bool failed = false;
    try
    {
        target.submit({ wide, { 0, 0, 33, 16 }, nullptr, { }, { }, 2 });
    } catch (const Error& error) { failed = error.code() == ErrorCode::RenderFailed; }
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

void streamingTest()
{
    check(terrainDensity({ 1280, 720 }, { 640, 360 }) == 2, "2x output was supersampled");
    check(terrainDensity({ 2560, 1440 }, { 1024, 576 }, 4096) == 2, "missing filter border at texture limit");
    check(terrainDensity({ 2560, 1440 }, { 1024, 576 }, 4098) == 4, "4x crop fits with a border");
    SurfaceHandle page, screen;
    page = SDL_CreateSurface(1100, 820, SDL_PIXELFORMAT_ARGB8888);
    screen = SDL_CreateSurface(1024, 800, SDL_PIXELFORMAT_ARGB8888);
    check(page && screen, "streaming surfaces");
    for (int y = 0; y < page->h; ++y)
        for (int x = 0; x < page->w; ++x)
            static_cast<Uint32*>(page->pixels)[y * page->pitch / 4 + x] = 0xff000000u | (y << 12) | x;
    RendererHandle renderer;
    renderer = SDL_CreateSoftwareRenderer(screen);
    check(renderer, "streaming renderer");
    SdlMapTarget target(*renderer.get());
    auto draw = [&](SDL_Rect view, uint64_t revision)
    {
        target.stats.begin(renderer);
        target.submit({ page, view, nullptr, { }, { }, revision });
        check(SDL_FlushRenderer(renderer), "flush streamed map");
        for (int y = 0; y < view.h; ++y)
        {
            auto* row = static_cast<Uint32*>(screen->pixels) + y * screen->pitch / 4;
            for (int x = 0; x < view.w; ++x)
                check(row[x] == (0xff000000u | ((y + view.y) << 12) | (x + view.x)), "stale pixel after pan");
        }
        return target.stats.uploadBytes;
    };
    const SDL_Rect start{ 2, 3, 1024, 800 }, moved{ 5, 5, 1024, 800 };
    constexpr uint64_t full = 1026 * 802 * 4;
    constexpr uint64_t strips = (1026 * 2 + 800 * 3) * 4;
    check(draw(start, 1) == full, "linear filtering needs a one-pixel border");
    check(draw(moved, 1) == strips && draw(start, 1) == strips, "panning should upload only the new strips");
    check(draw(start, 1) == 0, "unchanged map reuploaded");

    check(target.canStagePage(2), "staging unavailable");
    target.stageMapPage(page, start, 2);
    check(!target.pageStaged(2), "prediction should take two slices");
    check(draw(moved, 2) < full, "discarded partial prediction");
    target.stageMapPage(page, moved, 3);
    target.stageMapPage(page, start, 4);
    check(!target.pageStaged(4), "a changed prediction inherited another revision");
    target.stageMapPage(page, moved, 4);
    check(target.pageStaged(4) && draw(moved, 4) == strips, "complete prediction lost on handoff");
    check(draw(start, 0) == full && draw(start, 0) == full, "transient pages must always refresh");
    check(!target.canStagePage(6), "a transient viewport should not hold up the next page");
    check(draw(start, 5) == full && target.canStagePage(6), "staging did not resume after a transient frame");
}
}

int main()
{
    try
    {
        worldTest();
        sharedMapTest();
        animationTest();
        fighterTest();
        terrainTest();
        targetTest();
        streamingTest();
        return 0;
    } catch (const std::exception& e)
    {
        std::fprintf(stderr, "%s (%s)\n", e.what(), SDL_GetError());
        return 1;
    }
}
