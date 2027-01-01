#pragma once
#include <kys/map_effects/options.hpp>

namespace kys::map_effects::cli
{
// Optional adapters for hosts that expose the command-line switches.
// Return false for an unrecognised switch and consume its value on success.
bool parse(CombatArtwork& artwork, int& index, int argc, const char* const argv[]);
bool parse(EnvironmentOptions& options, int& index, int argc, const char* const argv[]);

inline constexpr const char* combatUsage
    = "[--fighters DIRECTORY | --no-fighters] [--vfx DIRECTORY | --no-vfx] "
      "[--vfx-extras | --no-vfx-extras] [--portraits DIRECTORY]";
inline constexpr const char* environmentUsage
    = "[--biomes DIRECTORY | --no-biomes] [--weather auto|clear|rain|storm|snow|mist|dust] "
      "[--light golden|day|night|cycle] [--no-reflections] [--no-details] "
      "[--battle-biomes | --no-battle-biomes] [--at-ms N]";
}
