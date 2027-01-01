#include <kys/map_effects.hpp>
#include <kys/map_effects/cli.hpp>
#include <cstdio>
#include <stdexcept>
#include <type_traits>

namespace fx = kys::map_effects;

static_assert(std::is_base_of_v<std::runtime_error, fx::Error>);
static_assert(std::is_error_code_enum_v<fx::ErrorCode>);
static_assert(noexcept(std::declval<const fx::Renderer&>().previewDepth(1, 1)));

namespace
{
void check(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

template <class F> void expectError(fx::ErrorCode code, F call)
{
    try
    {
        call();
    } catch (const fx::Error& error)
    {
        check(error.code() == code, error.what());
        check(std::string_view(error.code().category().name()) == "kys.map_effects", "unexpected category");
        return;
    }
    throw std::runtime_error("missing map effects exception");
}

std::optional<std::string> archive(const std::string& path)
{
    if (path == "mod/resource/pack.json") return R"({"version":2,"logicalTile":[36,18],"banks":{"world":4}})";
    if (path == "corrupt/pack.json") return "{";
    if (path == "incomplete/pack.json") return R"({"version":2})";
    if (path == "future/pack.json") return R"({"version":99})";
    return std::string{ };
}

void packErrors()
{
    fx::HdPack pack({ .archive = archive });
    pack.open("empty/");
    check(!pack.enabled(), "an absent optional pack should be ignored");
    expectError(fx::ErrorCode::NotFound,
        [&]
        {
            pack.open("", "missing");
        });
    expectError(fx::ErrorCode::InvalidMetadata,
        [&]
        {
            pack.open("", "corrupt");
        });
    expectError(fx::ErrorCode::InvalidMetadata,
        [&]
        {
            pack.open("", "incomplete");
        });
    expectError(fx::ErrorCode::UnsupportedVersion,
        [&]
        {
            pack.open("", "future");
        });
    expectError(fx::ErrorCode::NotFound,
        [&]
        {
            pack.open("mod/", std::nullopt, { .vfx = "missing" });
        });
    check(!pack.enabled(), "a failed overlay left a partial pack");
    pack.open("mod");
    check(pack.hasBase(), "failed to retry a corrected pack");
    check(!pack.numberedTile(fx::MapKind::World, 42), "missing metadata should be optional");
    expectError(fx::ErrorCode::InvalidArgument,
        [&]
        {
            pack.setDensity(0);
        });

    struct HostFailure
    {
    };

    int attempts = 0;
    fx::HdPack custom({ .archive = [&](const std::string&) -> std::optional<std::string>
        {
            ++attempts;
            throw HostFailure{ };
        } });
    try
    {
        custom.open("mod");
        check(false, "host exception was swallowed");
    } catch (const HostFailure&) { check(attempts == 1 && !custom.enabled(), "retried after a host failure"); }

    fx::Environment environment;
    expectError(fx::ErrorCode::NotFound,
        [&]
        {
            environment.open({ .directory = "absent-kit" });
        });
    check(!environment.active(), "a failed biome load left the environment active");
}

void errorInterop()
{
    const std::error_code missing = fx::ErrorCode::NotFound;
    check(missing == std::errc::no_such_file_or_directory, "missing file condition");
    check(fx::make_error_code(fx::ErrorCode::ReadFailed) == std::errc::io_error, "I/O condition");
    check(missing != fx::ErrorCode::ReadFailed, "different failures must have distinct codes");
    const char* argv[] = { "--weather", "not-a-weather" };
    int index = 0;
    fx::EnvironmentOptions options;
    expectError(fx::ErrorCode::InvalidArgument,
        [&]
        {
            fx::cli::parse(options, index, 2, argv);
        });
    expectError(fx::ErrorCode::InvalidArgument,
        []
        {
            fx::weatherName(static_cast<fx::Weather>(-1));
        });
    try
    {
        throw fx::Error(fx::ErrorCode::NotFound, "missing-file.json");
    } catch (const std::runtime_error& error)
    {
        check(std::string_view(error.what()).find("missing-file.json") != std::string_view::npos,
            "diagnostic lost the file name");
    }
}

struct Target final : fx::MapTarget
{
    void submit(const fx::PageView&) override { ++frames; }

    int frames = 0;
};

void drawResults()
{
    fx::SpriteGroup sprites;
    fx::HdPack pack;
    fx::Environment environment;
    fx::EnvironmentOptions options;
    fx::TerrainCache terrain;
    fx::DosPalette palette{ };
    auto map = std::make_unique<fx::WorldMap>();
    Target target;
    const fx::RenderContext context{ sprites, pack, environment, options, target };
    const fx::Camera camera{ 1, 2, 640, 360 };
    fx::Renderer renderer;
    fx::SpriteDraw actor;
    actor.blockX = 17;
    check(!renderer.hasBattleDepth() && !renderer.bindBattleDepth(actor) && actor.blockX == 17,
        "missing depth changed the host draw");
    auto depth = renderer.previewDepth(640, 360);
    check(!depth && depth.error() == fx::ErrorCode::NotReady
            && depth.error() == std::errc::resource_unavailable_try_again,
        "preview before first frame");
    depth = renderer.previewDepth(0, 360);
    check(!depth && depth.error() == fx::ErrorCode::InvalidArgument, "zero-sized preview");
    check(renderer.drawWorld(*map, context, camera) == fx::DrawResult::Fallback, "missing world kit");
    check(renderer.drawScene({ terrain, palette }, context, camera) == fx::DrawResult::Fallback, "missing scene kit");
    check(renderer.drawBattle({ terrain, palette }, context, camera) == fx::DrawResult::Fallback, "missing battle kit");
    expectError(fx::ErrorCode::InvalidArgument,
        [&]
        {
            (void)renderer.drawWorld(*map, context, { });
        });
    expectError(fx::ErrorCode::InvalidArgument,
        [&]
        {
            terrain.configure(640, 360, 0);
        });
    check(!target.frames, "a failed or fallback draw submitted a frame");
}
}

int main()
{
    try
    {
        errorInterop();
        packErrors();
        drawResults();
        return 0;
    } catch (const std::exception& exception)
    {
        std::fprintf(stderr, "%s\n", exception.what());
        return 1;
    }
}
