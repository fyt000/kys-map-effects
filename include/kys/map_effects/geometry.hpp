#pragma once
#include <array>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace kys::map_effects
{
struct Point
{
    int x = 0, y = 0;
};

struct WorldPlacement
{
    int depth = 0, id = 0, row = 0, column = 0;
};

// DOS world, scene and battle maps store doubled sprite IDs. Animation
// instructions can advance by one packed unit, displaying a sprite twice.
namespace mapPicture
{
constexpr int unitsPerSprite = 2;

constexpr int encode(int sprite) { return sprite * unitsPerSprite; }

constexpr int decode(int word) { return word / unitsPerSprite; }
}

enum class MapKind
{
    World,
    Scene,
    Battle
};

// A draw's role can differ from the stored plane. The upper plane holds
// both freestanding objects and art that inherits the supporting wall.
enum class DrawLayer
{
    Unspecified,
    Ground,
    RaisedGround,
    Building,
    Upper,
    Mounted,
    Event
};

namespace iso
{
// Logical pixels, before camera translation and output scaling.
constexpr int tileWidth = 36, tileHeight = 18;
constexpr int stepX = tileWidth / 2, stepY = tileHeight / 2;
constexpr int groundAnchorX = 17, groundAnchorY = 16;
constexpr int groundCenterX = stepX - groundAnchorX, groundCenterY = stepY - groundAnchorY;

constexpr int x(int i, int j) { return (j - i) * stepX; }

constexpr int y(int i, int j) { return (i + j) * stepY; }

constexpr std::pair<int, int> cell(int x, int y)
{
    static_assert(stepX == 2 * stepY);
    return { (2 * y - x) / tileWidth, (2 * y + x) / tileWidth };
}
}

namespace world
{
constexpr int side = 480, last = side - 1, cells = side * side;
using Grid = int16_t[side][side];

constexpr bool valid(int x, int y) { return unsigned(x) < side && unsigned(y) < side; }

constexpr bool interior(int x, int y) { return x > 0 && x < last && y > 0 && y < last; }

// Entrance records reserve zero for absent coordinates but can name the last row.
constexpr bool validEntrance(int x, int y) { return x > 0 && y > 0 && valid(x, y); }

constexpr int index(int x, int y) { return x * side + y; }
}

// Only the five packed MMAP planes are needed for placement and coastlines.
// Coordinates are [row][column]. Owner coordinates are plain cell indices.
struct WorldMap
{
    world::Grid earth{ }, surface{ }, building{ }, buildX{ }, buildY{ };
};

namespace scene
{
constexpr int side = 64, last = side - 1, cells = side * side;
using Grid = int16_t[side][side];

// The original event table stores the last frame before the first, and Y before X.
enum EventField
{
    EventBlocking = 0,
    EventUnknown = 1,    // Preserved in DOS edits but not interpreted by the engine.
    EventTalkScript = 2,
    EventItemScript = 3,
    EventStepScript = 4,
    EventPicture = 5,
    EventLastFrame = 6,
    EventFirstFrame = 7,
    EventFrameOffset = 8,
    EventY = 9,
    EventX = 10,
    EventFieldCount
};

constexpr int eventSlots = 200;
using EventRecord = std::array<int16_t, EventFieldCount>;
using EventTable = EventRecord[eventSlots];
static_assert(sizeof(EventTable) == 4400);    // One scene in alldef.grp

// The original scene renderer substitutes a raised black tile for this marker.
constexpr int ceilingMarker = 1941, ceilingLift = 50;

enum Plane
{
    Ground = 0,
    Building = 1,
    Upper = 2,
    Event = 3,
    Elevation = 4,
    UpperElevation = 5,
    PlaneCount
};

using Tiles = Grid[PlaneCount];
static_assert(sizeof(Tiles) == 49152);    // One scene in allsin.grp

constexpr bool valid(int i, int j) { return unsigned(i) < side && unsigned(j) < side; }

constexpr int index(int i, int j) { return i * side + j; }

constexpr int depth(int i, int j) { return 128 * (i + j) + j; }

// This order breaks ties in the ground expansion flood.
inline void neighbors(int i, int j, auto visit)
{
    if (i) visit(i - 1, j);
    if (i < last) visit(i + 1, j);
    if (j) visit(i, j - 1);
    if (j < last) visit(i, j + 1);
}

inline void neighbors(int cell, auto visit)
{
    neighbors(cell / side, cell % side,
        [&](int i, int j)
        {
            visit(index(i, j));
        });
}
}

namespace battle
{
// Only the ground and building planes come from the map. The rest belong
// to the live battle and must keep their original indices for scripts.
constexpr int terrainPlanes = 2;
using Terrain = scene::Grid[terrainPlanes];
}
}    // namespace kys::map_effects
