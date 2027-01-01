#include <kys/map_effects/cli.hpp>
#include <kys/map_effects/error.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>

namespace kys::map_effects
{
namespace
{
constexpr std::array<std::string_view, 7> weathers{ "auto", "clear", "rain", "storm", "snow", "mist", "dust" };
constexpr std::array<std::string_view, 4> lights{ "golden", "day", "night", "cycle" };

template <class T, size_t N> T option(std::string_view input, const std::array<std::string_view, N>& names)
{
    const auto it = std::ranges::find(names, input);
    if (it == names.end()) throw Error(ErrorCode::InvalidArgument, "Unknown environment option: " + std::string(input));
    return T(it - names.begin());
}
}

std::string_view weatherName(Weather weather)
{
    if (size_t(weather) >= weathers.size()) throw Error(ErrorCode::InvalidArgument, "Weather value");
    return weathers[size_t(weather)];
}

std::string_view sunlightName(Sunlight light)
{
    if (size_t(light) >= lights.size()) throw Error(ErrorCode::InvalidArgument, "Sunlight value");
    return lights[size_t(light)];
}

bool cli::parse(EnvironmentOptions& options, int& i, int argc, const char* const argv[])
{
    if (!argv || i < 0 || i >= argc || !argv[i]) throw Error(ErrorCode::InvalidArgument, "Argument index");
    std::string_view arg(argv[i]);
    auto next = [&]() -> std::string_view
    {
        if (++i == argc || !argv[i] || !argv[i][0] || std::string_view(argv[i]).starts_with("--"))
            throw Error(ErrorCode::InvalidArgument, "Missing value for " + std::string(arg));
        return argv[i];
    };
    if (arg == "--biomes" || arg == "--no-biomes")
    {
        if (!options.directory.empty() || !options.enabled)
            throw Error(ErrorCode::InvalidArgument, "Choose one biome kit or --no-biomes");
        if (arg == "--no-biomes")
            options.enabled = false;
        else
            options.directory = next();
    }
    else if (arg == "--weather")
        options.weather = option<Weather>(next(), weathers);
    else if (arg == "--light")
    {
        options.light = option<Sunlight>(next(), lights);
        options.explicitLight = true;
    }
    else if (arg == "--no-reflections")
        options.reflections = false;
    else if (arg == "--no-details")
        options.details = false;
    else if (arg == "--battle-biomes" || arg == "--no-battle-biomes")
    {
        if (options.battleLighting.has_value())
            throw Error(ErrorCode::InvalidArgument, "Choose one battle lighting setting");
        options.battleLighting = arg == "--battle-biomes";
    }
    else if (arg == "--at-ms")
    {
        const auto value = next();
        uint64_t n{ };
        auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), n);
        if (error != std::errc{ } || end != value.data() + value.size() || n > 86400000)
            throw Error(ErrorCode::InvalidArgument, "Use --at-ms with an integer from 0 to 86400000");
        options.fixedTime = n;
    }
    else
        return false;
    return true;
}

void EnvironmentOptions::discover(const std::string& mod, bool hasBase)
{
    // A kit belongs to its game. Never pick up another mod's assets from
    // the process working directory, or implicitly load art in Classic mode.
    if (!directory.empty() && !hasBase) throw Error(ErrorCode::InvalidArgument, "A biome kit requires HD artwork");
    if (enabled && hasBase && directory.empty())
    {
        const auto kit = std::filesystem::path(mod) / "biomes";
        std::error_code ec;
        if (std::filesystem::is_regular_file(kit / "biome.json", ec)) directory = kit.generic_string();
        if (ec && ec != std::errc::no_such_file_or_directory && ec != std::errc::not_a_directory)
            throw Error(ErrorCode::ReadFailed, kit.generic_string() + " (" + ec.message() + ")");
    }
}

void EnvironmentOptions::validate() const
{
    weatherName(weather);
    sunlightName(light);
    // Numbered map animations also use the capture clock without a biome kit.
    if (directory.empty()
        && (weather != Weather::Auto || explicitLight || light != defaultLight || !reflections || !details
            || battleLighting.has_value()))
        throw Error(ErrorCode::InvalidArgument, "Environment controls require a biome directory");
}

bool cli::parse(CombatArtwork& options, int& i, int argc, const char* const argv[])
{
    if (!argv || i < 0 || i >= argc || !argv[i]) throw Error(ErrorCode::InvalidArgument, "Argument index");
    using VfxExtras = CombatArtwork::VfxExtras;
    const std::string_view option(argv[i]);
    if (option == "--vfx-extras" || option == "--no-vfx-extras")
    {
        if (options.extras != VfxExtras::Auto)
            throw Error(ErrorCode::InvalidArgument, "Specify only one of --vfx-extras and --no-vfx-extras");
        options.extras = option == "--vfx-extras" ? VfxExtras::Required : VfxExtras::Disabled;
        return true;
    }
    if (option == "--no-fighters")
    {
        if (options.noFighters || !options.fighters.empty())
            throw Error(ErrorCode::InvalidArgument, "--no-fighters cannot be combined with --fighters");
        options.noFighters = true;
        return true;
    }
    if (option == "--no-vfx")
    {
        if (options.noVfx || !options.vfx.empty())
            throw Error(ErrorCode::InvalidArgument, "--no-vfx cannot be combined with --vfx");
        options.noVfx = true;
        return true;
    }
    if (option != "--fighters" && option != "--vfx" && option != "--portraits") return false;
    if ((option == "--fighters" && options.noFighters) || (option == "--vfx" && options.noVfx))
        throw Error(ErrorCode::InvalidArgument, std::string(option) + " conflicts with its --no-* switch");
    auto& dir = option == "--fighters" ? options.fighters : option == "--portraits" ? options.portraits : options.vfx;
    if (!dir.empty() || i + 1 >= argc || !argv[i + 1] || !*argv[i + 1]
        || std::string_view(argv[i + 1]).starts_with("--"))
        throw Error(ErrorCode::InvalidArgument, std::string(option) + " requires one pack directory");
    dir = argv[++i];
    return true;
}

void CombatArtwork::validate(const std::optional<std::string>& base) const
{
    if (base && base->empty()
        && (!fighters.empty() || !vfx.empty() || !portraits.empty() || extras != VfxExtras::Auto || noFighters
            || noVfx))
        throw Error(ErrorCode::InvalidArgument, "Classic graphics cannot be combined with combat artwork");
    if (noVfx && extras == VfxExtras::Required)
        throw Error(ErrorCode::InvalidArgument, "Effect accents require effect artwork");
}
}
